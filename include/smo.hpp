#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <queue>
#include <random>
#include <string>
#include <vector>

// Одна заявка на анализ телеметрии.
class Request {
public:
    Request() = default;
    Request(int id, int sourceId, double arrivalTime);
    int id() const { return id_; }
    int sourceId() const { return sourceId_; }
    double arrivalTime() const { return arrivalTime_; }
    void markStarted(double now) { startTime_ = now; }
    void markFinished(double now) { endTime_ = now; }
    double waitingTime() const;
    double serviceTime() const;

private:
    int id_ = 0;
    int sourceId_ = 0;
    double arrivalTime_ = 0;
    double startTime_ = 0;
    double endTime_ = 0;
};

class Source {
public:
    Source(int id, double minInterval, double maxInterval, std::mt19937& rng);
    Request generateRequest(double now);
    double nextInterval();
    int id() const { return id_; }
    int generatedCount() const { return generatedCount_; }

private:
    int id_;
    double minInterval_;
    double maxInterval_;
    int generatedCount_ = 0;
    std::mt19937& rng_;
};

class Buffer {
public:
    explicit Buffer(int capacity);
    bool hasSpace() const;
    void put(const Request& request);
    Request evictLowestPriority();
    std::vector<Request> waiting() const;
    Request take(int requestId);
    int capacity() const { return capacity_; }

private:
    int capacity_;
    std::vector<Request> requests_;
};

// Сводные значения одного завершённого прогона СМО.
struct RunSourceStatistics {
    int generated = 0;
    int refused = 0;
    int completed = 0;
    double sumWait = 0.0;
    double sumWaitSquares = 0.0;
    double sumService = 0.0;
    double sumServiceSquares = 0.0;
};

struct RunDeviceStatistics {
    int served = 0;
    double busyTime = 0.0;
};

struct RunStatistics {
    std::vector<RunSourceStatistics> sources;
    std::vector<RunDeviceStatistics> devices;
    double realizationTime = 0.0;
};

class SelectionDispatcher;
class Simulation;

class PlacementDispatcher {
public:
    PlacementDispatcher(Buffer& buffer, SelectionDispatcher& selection);
    void receive(const Request& request);
    int refusedFor(int sourceId) const;

private:
    Buffer& buffer_;
    SelectionDispatcher& selection_;
    std::map<int, int> refusedBySource_;
};

class Device {
public:
    Device(int id, double lambda, std::mt19937& rng);
    bool isFree() const;
    double serve(const Request& request, double now);
    Request finish(double now);
    int id() const { return id_; }
    int servedCount() const { return servedCount_; }
    double busyTime() const { return busyTime_; }
    const Request& currentRequest() const { return currentRequest_; }

private:
    int id_;
    bool busy_ = false;
    Request currentRequest_;
    double busyTime_ = 0;
    double lambda_;
    int servedCount_ = 0;
    std::mt19937& rng_;
};

class SelectionDispatcher {
public:
    SelectionDispatcher(Buffer& buffer, std::vector<Device>& devices, Simulation& model);
    void onEvicted(int requestId);
    // Помечает завершение обслуживания заявки активного пакета.
    void onFinished(const Request& request);
    // canStartBatch разрешает новый пакет после освобождения или полного простоя.
    void dispatch(double now, bool canStartBatch);
    bool hasActiveBatch() const { return activeBatch_; }
    int activeSourceId() const { return activeSourceId_; }
    int inService() const { return inService_; }
    bool verbose() const;
    int pointerDeviceId() const { return pointer_ + 1; }
    const std::vector<int>& batchIds() const { return batchIds_; }

private:
    void chooseBatch();
    int findFreeDevice() const;

    Buffer& buffer_;
    std::vector<Device>& devices_;
    Simulation& model_;
    int pointer_ = 0;
    std::vector<int> batchIds_; // Ожидающие ID зафиксированного пакета
    bool activeBatch_ = false;
    int activeSourceId_ = 0;
    int inService_ = 0; // Число заявок пакета, ещё обрабатываемых приборами
};

class Simulation {
public:
    Simulation(int sourceCount, int deviceCount, int bufferCapacity,
               double generationEndTime, double minInterval,
               double maxInterval, double meanServiceTime, unsigned seed,
               bool verbose = true, int generationLimit = 0);

    bool step();
    void scheduleFinish(int requestId, int deviceId, double time);
    void runAuto();
    void showResults() const;
    RunStatistics statistics() const;
    bool verbose() const { return verbose_; }

private:
    struct Event {
        double time;
        std::uint64_t order;
        int type;        // 0 = генерация, 1 = завершение обслуживания
        int sourceId;
        int deviceId;
        int requestId;

        bool operator>(const Event& other) const;
    };

    void scheduleGeneration(int sourceId, double time);
    void showState() const;

    std::mt19937 rng_;
    std::vector<Source> sources_;
    std::vector<Device> devices_;
    Buffer buffer_;
    SelectionDispatcher selection_;
    PlacementDispatcher placement_;
    std::priority_queue<Event, std::vector<Event>, std::greater<Event>> events_;
    std::uint64_t nextOrder_ = 0;
    double currentTime_ = 0;
    double generationEndTime_;
    bool verbose_ = true;
    int generationLimit_ = 0;
    int generatedTotal_ = 0;
    std::map<int, std::vector<double>> waitsBySource_;
    std::map<int, std::vector<double>> servicesBySource_;
};
