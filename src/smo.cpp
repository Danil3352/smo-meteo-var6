#include "smo.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <sstream>
#include <utility>

namespace
{

    template <typename T>
    void cell(const T& value, int width) {
        std::ostringstream out;
        out << std::fixed << std::setprecision(3) << value;
        const std::string s = out.str();
        int symbols = 0;
        for (unsigned char c : s) if ((c & 0xC0) != 0x80) ++symbols;
        std::cout << std::string(std::max(0, width - symbols), ' ') << s << " |";
    }

    double average(const std::vector<double>& values) {
        if (values.empty()) return 0.0;
        return std::accumulate(values.begin(), values.end(), 0.0) / values.size();
    }

    double variance(const std::vector<double>& values) {
        if (values.empty()) return 0.0;
        const double mean = average(values);
        double sum = 0;
        for (double x : values) sum += (x - mean) * (x - mean);
        return sum / values.size();
    }

}

Request::Request(int id, int sourceId, double arrivalTime): 
    id_(id),
    sourceId_(sourceId),
    arrivalTime_(arrivalTime)
{}

double Request::waitingTime() const { return startTime_ - arrivalTime_; }
double Request::serviceTime() const { return endTime_ - startTime_; }

Source::Source(int id, double minInterval, double maxInterval, std::mt19937& rng): 
    id_(id),
    minInterval_(minInterval),
    maxInterval_(maxInterval),
    rng_(rng)
{}

Request Source::generateRequest(double now)
{
    static int nextRequestId = 1;
    ++generatedCount_;
    return Request(nextRequestId++, id_, now);
}

double Source::nextInterval()
{
    std::uniform_real_distribution<double> distribution(minInterval_, maxInterval_);
    return distribution(rng_);
}

Buffer::Buffer(int capacity): 
    capacity_(capacity)
{
    if (capacity <= 0) throw std::invalid_argument("Размер буфера должен быть положительным");
}

bool Buffer::hasSpace() const { return requests_.size() < static_cast<std::size_t>(capacity_); }

void Buffer::put(const Request& request)
{
    if (!hasSpace()) throw std::logic_error("Нет места в буфере");
    requests_.push_back(request); // Д1ОЗ2: ставим в конец
}

Request Buffer::evictLowestPriority()
{
    if (requests_.empty()) throw std::logic_error("Нельзя вытеснить из пустого буфера");
    // Д1ОО2: больший номер источника = меньший приоритет.
    // При равенстве вытесняем самую новую заявку.
    auto victim = std::max_element(requests_.begin(), requests_.end(),
        [](const Request& a, const Request& b) {
            if (a.sourceId() != b.sourceId()) return a.sourceId() < b.sourceId();
            if (a.arrivalTime() != b.arrivalTime()) return a.arrivalTime() < b.arrivalTime();
            return a.id() < b.id();
        });
    Request result = *victim;
    requests_.erase(victim); // Д1ОЗ2: оставшиеся автоматически сдвигаются
    return result;
}

std::vector<Request> Buffer::waiting() const { return requests_; }

Request Buffer::take(int requestId)
{
    auto it = std::find_if(requests_.begin(), requests_.end(), [requestId](const Request& r) { return r.id() == requestId; });
    if (it == requests_.end()) throw std::logic_error("Заявка пакета отсутствует в буфере");
    Request result = *it;
    requests_.erase(it);
    return result;
}

PlacementDispatcher::PlacementDispatcher(Buffer& buffer, SelectionDispatcher& selection): 
    buffer_(buffer),
    selection_(selection) 
{}

void PlacementDispatcher::receive(const Request& request)
{
    // Д1ОО2: постановка и вытеснение. Новый пакет здесь не запускается.
    if (!buffer_.hasSpace()) {
        Request victim = buffer_.evictLowestPriority();
        ++refusedBySource_[victim.sourceId()];
        selection_.onEvicted(victim.id());
        if (selection_.verbose()) std::cout << "  [Д1ОО2] Вытеснена заявка " << victim.id() << " источника И" << victim.sourceId() << "\n";
    }
    buffer_.put(request);
    if (selection_.verbose()) std::cout << "  [Д1ОЗ2] Заявка " << request.id() << " (И" << request.sourceId() << ") поставлена в конец буфера\n";
}

int PlacementDispatcher::refusedFor(int sourceId) const
{
    auto it = refusedBySource_.find(sourceId);
    return it == refusedBySource_.end() ? 0 : it->second;
}

Device::Device(int id, double lambda, std::mt19937& rng): 
    id_(id),
    lambda_(lambda),
    rng_(rng) 
{}

bool Device::isFree() const { return !busy_; }

double Device::serve(const Request& request, double now)
{
    if (busy_) throw std::logic_error("Прибор уже занят");
    currentRequest_ = request;
    currentRequest_.markStarted(now);
    busy_ = true;
    std::exponential_distribution<double> distribution(lambda_); // ПЗ1
    return std::max(1e-9, distribution(rng_));
}

Request Device::finish(double now)
{
    if (!busy_) throw std::logic_error("Прибор уже свободен");
    currentRequest_.markFinished(now);
    busyTime_ += currentRequest_.serviceTime();
    ++servedCount_;
    busy_ = false;
    return currentRequest_;
}

SelectionDispatcher::SelectionDispatcher(Buffer& buffer, std::vector<Device>& devices, Simulation& model): 
    buffer_(buffer),
    devices_(devices),
    model_(model)
{}

bool SelectionDispatcher::verbose() const { return model_.verbose(); }

void SelectionDispatcher::onEvicted(int requestId)
{
    auto it = std::find(batchIds_.begin(), batchIds_.end(), requestId);
    if (it != batchIds_.end()) {
        batchIds_.erase(it);
        if (verbose()) std::cout << "  [Д2Б5] Вытесненная заявка " << requestId << " удалена из ожидающих заявок пакета\n";
    }
}

int SelectionDispatcher::findFreeDevice() const
{
    for (std::size_t offset = 0; offset < devices_.size(); ++offset) {
        int index = (pointer_ + static_cast<int>(offset)) % static_cast<int>(devices_.size());
        if (devices_[index].isFree()) return index;
    }
    return -1;
}

void SelectionDispatcher::chooseBatch()
{
    const auto requests = buffer_.waiting();
    if (requests.empty()) return;
    int bestSource = requests.front().sourceId();
    for (const Request& r : requests) bestSource = std::min(bestSource, r.sourceId());
    for (const Request& r : requests) {
        if (r.sourceId() == bestSource) batchIds_.push_back(r.id());
    }
    activeBatch_ = true;
    activeSourceId_ = bestSource;
    inService_ = 0;
    if (verbose()) std::cout << "  [Д2Б5] Создан фиксированный пакет источника И"
              << bestSource << " из " << batchIds_.size() << " заявок\n";
}

void SelectionDispatcher::onFinished(const Request& request)
{
    if (!activeBatch_ || inService_ <= 0 || request.sourceId() != activeSourceId_)
        throw std::logic_error("Завершена заявка вне текущего пакета");
    --inService_;
    if (verbose()) std::cout << "  [Д2Б5] В обслуживании из текущего пакета осталось: " << inService_ << "\n";
    if (inService_ == 0 && batchIds_.empty()) {
        if (verbose()) std::cout << "  [Д2Б5] Пакет И" << activeSourceId_ << " полностью обслужен\n";
        activeBatch_ = false;
        activeSourceId_ = 0;
    }
}

void SelectionDispatcher::dispatch(double now, bool canStartBatch)
{
    if (!activeBatch_) {
        if (!canStartBatch || buffer_.waiting().empty()) return;
        chooseBatch();
    }

    while (!batchIds_.empty()) {
        const int index = findFreeDevice();
        if (index < 0) break;

        const int requestId = batchIds_.front();
        Request request = buffer_.take(requestId);
        batchIds_.erase(batchIds_.begin());

        Device& device = devices_[index];
        const double duration = device.serve(request, now);
        ++inService_;
        pointer_ = (index + 1) % static_cast<int>(devices_.size());
        model_.scheduleFinish(request.id(), device.id(), now + duration);
        if (verbose()) std::cout << "  [Д2П2, ПЗ1] Заявка " << request.id() << " -> П" << device.id() << ", окончание в t=" << now + duration << "\n";
    }
}

bool Simulation::Event::operator>(const Event& other) const
{
    if (time != other.time) return time > other.time;
    return order > other.order;
}

Simulation::Simulation(int sourceCount, int deviceCount, int bufferCapacity,
                       double generationEndTime, double minInterval,
                       double maxInterval, double meanServiceTime, unsigned seed, bool verbose, int generationLimit): 
    rng_(seed),
    buffer_(bufferCapacity),
    selection_(buffer_, devices_, *this),
    placement_(buffer_, selection_),
    generationEndTime_(generationEndTime),
    verbose_(verbose),
    generationLimit_(generationLimit)
{
    if (sourceCount <= 0 || deviceCount <= 0 || generationEndTime <= 0 ||
        minInterval <= 0 || maxInterval < minInterval || meanServiceTime <= 0 || generationLimit < 0) {
        throw std::invalid_argument("Некорректные параметры системы");
    }
    sources_.reserve(sourceCount);
    devices_.reserve(deviceCount);
    for (int i = 1; i <= sourceCount; ++i)
        sources_.emplace_back(i, minInterval, maxInterval, rng_);
    for (int i = 1; i <= deviceCount; ++i)
        devices_.emplace_back(i, 1.0 / meanServiceTime, rng_);
    for (Source& source : sources_) {
        scheduleGeneration(source.id(), source.nextInterval());
    }
}

void Simulation::scheduleGeneration(int sourceId, double time)
{
    if (generationLimit_ > 0 || time <= generationEndTime_)
        events_.push(Event{time, nextOrder_++, 0, sourceId, 0, 0});
}

void Simulation::scheduleFinish(int requestId, int deviceId, double time)
{
    if (time < currentTime_ || !std::isfinite(time))
        throw std::logic_error("Неверное время завершения обслуживания");
    events_.push(Event{time, nextOrder_++, 1, 0, deviceId, requestId});
}

bool Simulation::step()
{
    // В автоматическом режиме после N заявок не создаём новые,
    // но продолжаем обслуживать заявки, оставшиеся в системе.
    while (generationLimit_ > 0 && generatedTotal_ >= generationLimit_ &&
           !events_.empty() && events_.top().type == 0) events_.pop();
    if (events_.empty()) return false;
    Event event = events_.top();
    events_.pop();
    currentTime_ = event.time;
    if (verbose_) std::cout << "\n=== t=" << currentTime_ << " ===\n";

    bool canStartBatch = false;
    if (event.type == 0) {
        Source& source = sources_.at(event.sourceId - 1);
        Request request = source.generateRequest(currentTime_);
        ++generatedTotal_;
        if (verbose_) std::cout << "  Генерация: И" << source.id() << " создал заявку " << request.id() << "\n";
        scheduleGeneration(source.id(), currentTime_ + source.nextInterval());
        placement_.receive(request);
        // Исключение для старта: без него система никогда не обслужит
        canStartBatch = std::all_of(devices_.begin(), devices_.end(),
                                    [](const Device& d) { return d.isFree(); });
    } else {
        Device& device = devices_.at(event.deviceId - 1);
        Request completed = device.finish(currentTime_);
        if (completed.id() != event.requestId)
            throw std::logic_error("Событие завершения не совпадает с заявкой прибора");
        waitsBySource_[completed.sourceId()].push_back(completed.waitingTime());
        servicesBySource_[completed.sourceId()].push_back(completed.serviceTime());
        if (verbose_) std::cout << "  Завершена заявка " << completed.id() << " на П"
                  << device.id() << " (ожидание=" << completed.waitingTime()
                  << ", обслуживание=" << completed.serviceTime() << ")\n";
        selection_.onFinished(completed);
        canStartBatch = true;
    }
    selection_.dispatch(currentTime_, canStartBatch);
    // Инвариант: в один момент на приборах не могут быть заявки разных пакетов.
    int busyCount = 0;
    for (const Device& d : devices_) {
        if (!d.isFree()) {
            ++busyCount;
            if (!selection_.hasActiveBatch() ||
                d.currentRequest().sourceId() != selection_.activeSourceId())
                throw std::logic_error("Прибор обслуживает заявку чужого пакета");
        }
    }
    if (busyCount != selection_.inService())
        throw std::logic_error("Счётчик inService не совпадает с занятостью приборов");

    if (verbose_) showState();
    return true;
}

void Simulation::showState() const 
{
    int generated = 0;
    int refused = 0;
    std::cout << "\n  Источники (номер | создано | отказов):\n";
    for (const Source& source : sources_) {
        generated += source.generatedCount();
        refused += placement_.refusedFor(source.id());
        std::cout << "    И" << source.id() << " | " << source.generatedCount()
                  << " | " << placement_.refusedFor(source.id()) << "\n";
    }
    std::cout << "  Буфер " << buffer_.waiting().size() << '/' << buffer_.capacity() << ": ";
    for (const Request& r : buffer_.waiting()) {
        std::cout << '[' << r.id() << ":И" << r.sourceId() << "] ";
    }
    std::cout << "\n  Приборы:\n";
    for (const Device& d : devices_) {
        std::cout << "    П" << d.id() << ": ";
        if (d.isFree()) std::cout << "свободен\n";
        else std::cout << "занят (заявка " << d.currentRequest().id() << ")\n";
    }
    std::cout << "  Указатель Д2П2 -> П" << selection_.pointerDeviceId() << '\n';
    std::cout << "  Текущий пакет: ";
    if (selection_.hasActiveBatch())
        std::cout << "И" << selection_.activeSourceId()
                  << " (на приборах " << selection_.inService() << "); ";
    else std::cout << "нет; ";
    std::cout << "ожидающие ID: ";
    if (selection_.batchIds().empty()) std::cout << "нет";
    else for (int id : selection_.batchIds()) std::cout << id << ' ';
    std::cout << "\n  Отказы: " << refused << '/' << generated << " = "
              << (generated ? 100.0 * refused / generated : 0.0) << "%\n";

    std::cout << "  Календарь будущих событий (время | тип | объект):\n";
    auto calendar = events_;
    if (calendar.empty()) std::cout << "    пуст\n";
    while (!calendar.empty()) {
        const Event e = calendar.top();
        calendar.pop();
        std::cout << "    " << e.time << " | ";
        if (e.type == 0) std::cout << "генерация | И" << e.sourceId;
        else std::cout << "завершение | П" << e.deviceId << ", заявка " << e.requestId;
        std::cout << '\n';
    }
}

void Simulation::runAuto()
{
    while (step()) {}
    showResults();
}

void Simulation::showResults() const
{
    std::cout << "\n========== ИТОГИ (ОР1) ==========\n";
    std::cout << "Источники — отказы:\n";
    cell("И", 4); cell("ген", 9); cell("отказ", 9); cell("Pотк", 9); std::cout << '\n';
    for (const Source& s : sources_) {
        const int refused = placement_.refusedFor(s.id());
        const double p = s.generatedCount() ? static_cast<double>(refused) / s.generatedCount() : 0.0;
        cell("И" + std::to_string(s.id()), 4); cell(s.generatedCount(), 9);
        cell(refused, 9); cell(p, 9); std::cout << '\n';
    }
    std::cout << "\nИсточники — временные характеристики:\n";
    cell("И", 4); cell("Tож", 10); cell("Tобсл", 10); cell("Tсист", 10);
    cell("Dож", 10); cell("Dобсл", 10); std::cout << '\n';
    for (const Source& s : sources_) {
        const auto waitIt = waitsBySource_.find(s.id());
        const auto servIt = servicesBySource_.find(s.id());
        const std::vector<double> empty;
        const auto& waits = waitIt == waitsBySource_.end() ? empty : waitIt->second;
        const auto& services = servIt == servicesBySource_.end() ? empty : servIt->second;
        double w = average(waits), d = average(services);
        cell("И" + std::to_string(s.id()), 4); cell(w, 10); cell(d, 10);
        cell(w + d, 10); cell(variance(waits), 10); cell(variance(services), 10);
        std::cout << '\n';
    }
    std::cout << "\nПриборы:\n";
    cell("П", 4); cell("обработано", 12); cell("время занятости", 19); cell("Kисп", 9);
    std::cout << '\n';
    for (const Device& d : devices_) {
        const double utilization = currentTime_ > 0 ? d.busyTime() / currentTime_ : 0.0;
        cell("П" + std::to_string(d.id()), 4); cell(d.servedCount(), 12);
        cell(d.busyTime(), 19); cell(utilization, 9); std::cout << '\n';
    }
    std::cout << "Время реализации: " << std::fixed << std::setprecision(3)
              << currentTime_ << "\n";
}

RunStatistics Simulation::statistics() const
{
    RunStatistics result;
    result.realizationTime = currentTime_;

    for (const Source& s : sources_) {
        RunSourceStatistics item;
        item.generated = s.generatedCount();
        item.refused = placement_.refusedFor(s.id());

        const auto waitIt = waitsBySource_.find(s.id());
        if (waitIt != waitsBySource_.end()) {
            for (double x : waitIt->second) {
                ++item.completed;
                item.sumWait += x;
                item.sumWaitSquares += x * x;
            }
        }

        const auto servIt = servicesBySource_.find(s.id());
        if (servIt != servicesBySource_.end()) {
            for (double x : servIt->second) {
                item.sumService += x;
                item.sumServiceSquares += x * x;
            }
        }

        if (item.generated != item.refused + item.completed)
            throw std::logic_error("Нарушен баланс заявок источника");
        result.sources.push_back(item);
    }

    for (const Device& d : devices_)
        result.devices.push_back({d.servedCount(), d.busyTime()});

    return result;
}
