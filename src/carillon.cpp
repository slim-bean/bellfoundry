#include "bellfoundry/carillon.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <stdexcept>
#include <thread>

namespace bellfoundry {
namespace {
// First-order scattering: the pressure from all *other* bells drives the
// receiver's principal doublets. Never feed the response back into the bus.
struct Response {
    struct Pole { double a, b, gain, y = 0, z = 0; };
    std::array<Pole, 10> poles{};
    std::size_t count = 0, life = 0, left = 0;

    void tune(const Bell& bell, int rate) noexcept {
        count = std::min(poles.size(), bell.modeCount());
        for (std::size_t i = 0; i < count; ++i) {
            const auto& m = bell.mode(i);
            const double r = std::pow(.001, 1 / (m.t60 * rate));
            const double w = 6.283185307179586 * m.hz / rate;
            // Normalize near resonance so a long T60 doesn't create huge gain.
            poles[i] = {2*r*std::cos(w), r*r, .5*m.radiation*(1-r*r)*std::sin(w)};
            life = std::max(life, static_cast<std::size_t>(1.8 * m.t60 * rate));
        }
    }
    void clear() noexcept {
        left = 0;
        for (auto& p : poles) p.y = p.z = 0;
    }
    double sample(double pressure) noexcept {
        if (pressure != 0) left = life;
        if (!left) return 0;
        double sum = 0;
        for (std::size_t i = 0; i < count; ++i) {
            auto& p = poles[i];
            const double next = p.a*p.y - p.b*p.z + p.gain*pressure;
            p.z = p.y;
            p.y = next;
            sum += next;
        }
        if (--left == 0) clear();
        return sum;
    }
};

struct Voice {
    Bell bell;
    Response receiver;
    std::array<float, Carillon::block> mono{};
    std::size_t cost = 0;
};
} // namespace

struct Carillon::Impl {
    Room room;
    std::vector<Voice> voices;
    std::array<Voice*, maxBells> jobs{};
    std::vector<std::thread> workers;
    std::mutex mutex;
    std::condition_variable start, done;
    std::atomic<std::size_t> cursor{0};
    std::size_t generation = 0, pending = 0, frames = 0, jobCount = 0;
    bool stopping = false, simd = false;
    double coupling = 0, gain;

    Impl(const std::vector<Patch>& patches, const Ensemble& setup) : gain(setup.gain) {
        if (patches.empty() || patches.size() > maxBells || !setup.threads || setup.threads > maxThreads ||
            !(setup.sympathy >= 0 && setup.sympathy <= 1) || !(gain >= 0 && gain <= 1) ||
            !room.configure(setup.space, setup.sampleRate))
            throw std::invalid_argument("Invalid ensemble settings");
        voices.resize(patches.size());
        if (voices.size() > 1) coupling = setup.sympathy / std::sqrt(voices.size() - 1.);
        for (std::size_t i = 0; i < voices.size(); ++i) {
            const auto& p = patches[i];
            auto& v = voices[i];
            if (!v.bell.cast(p.design, setup.sampleRate)) throw std::invalid_argument("Invalid bell design");
            if (p.family != Family::All) {
                std::size_t k = 0;
                while (k < v.bell.modeCount() && v.bell.mode(k).family != p.family) ++k;
                if (k == v.bell.modeCount()) throw std::invalid_argument("No modes in selected family");
                v.bell.listen(p.design.modes, p.family);
            }
            simd = v.bell.enableSIMD(setup.simd);
            if (coupling) v.receiver.tune(v.bell, setup.sampleRate);
        }
        const auto n = std::min<std::size_t>(setup.threads, voices.size());
        workers.reserve(n-1);
        try {
            for (std::size_t i = 1; i < n; ++i) workers.emplace_back([this] { worker(); });
        } catch (...) {
            stop();
            throw;
        }
    }

    ~Impl() { stop(); }
    void stop() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }
        start.notify_all();
        for (auto& thread : workers) thread.join();
    }
    void worker() {
        std::unique_lock<std::mutex> lock(mutex);
        std::size_t seen = 0;
        for (;;) {
            start.wait(lock, [&] { return stopping || seen != generation; });
            if (stopping) return;
            seen = generation;
            lock.unlock();
            claim();
            lock.lock();
            if (--pending == 0) done.notify_one();
        }
    }
    void claim() noexcept {
        for (;;) {
            const auto i = cursor.fetch_add(1, std::memory_order_relaxed);
            if (i >= jobCount) return;
            auto& v = *jobs[i];
            v.bell.render(v.mono.data(), frames);
        }
    }
    void synthesize() {
        if (workers.empty() || jobCount < 2) {
            for (std::size_t i = 0; i < jobCount; ++i) jobs[i]->bell.render(jobs[i]->mono.data(), frames);
            return;
        }
        // Reserve the largest banks first. Threads can pick up additional
        // jobs; no thread is permanently stuck with all the bass bells.
        std::sort(jobs.begin(), jobs.begin()+jobCount, [](const Voice* a, const Voice* b) { return a->cost > b->cost; });
        {
            std::lock_guard<std::mutex> lock(mutex);
            cursor.store(0, std::memory_order_relaxed);
            pending = workers.size();
            ++generation;
        }
        start.notify_all();
        claim();
        std::unique_lock<std::mutex> lock(mutex);
        done.wait(lock, [&] { return !pending; });
    }
    void process(float* out, std::size_t n) {
        frames = n;
        jobCount = 0;
        for (auto& v : voices) {
            if (v.bell.active()) {
                v.cost = v.bell.activeModes();
                jobs[jobCount++] = &v;
            } else {
                std::fill_n(v.mono.begin(), n, 0.f);
            }
        }
        synthesize();
        // Fixed reduction order, regardless of who ran each job. One
        // double-precision pressure bus, one room, one final peak guard.
        double bus[block]{};
        for (const auto& v : voices)
            for (std::size_t j = 0; j < n; ++j) bus[j] += v.mono[j];
        float dry[block];
        for (std::size_t j = 0; j < n; ++j) {
            double sum = bus[j];
            if (coupling) {
                for (auto& v : voices) sum += coupling * v.receiver.sample(bus[j] - v.mono[j]);
            }
            dry[j] = static_cast<float>(sum * gain);
        }
        room.process(dry, out, n);
    }
};

Carillon::Carillon(const std::vector<Patch>& bells, Ensemble setup) : impl_(std::make_unique<Impl>(bells, setup)) {}
Carillon::~Carillon() = default;
const Bell& Carillon::bell(std::size_t index) const { return impl_->voices.at(index).bell; }
unsigned Carillon::threads() const noexcept { return static_cast<unsigned>(impl_->workers.size()+1); }
bool Carillon::vectorized() const noexcept { return impl_->simd; }
bool Carillon::strike(std::size_t index, const Strike& s) noexcept {
    return index < impl_->voices.size() && impl_->voices[index].bell.strike(s);
}
void Carillon::render(float* out, std::size_t frames) {
    while (frames) {
        const auto n = std::min(block, frames);
        impl_->process(out, n);
        out += n*2;
        frames -= n;
    }
}
void Carillon::silence() noexcept {
    for (auto& v : impl_->voices) {
        v.bell.silence();
        v.receiver.clear();
    }
    impl_->room.clear();
}
bool Carillon::active() const noexcept {
    if (impl_->room.active()) return true;
    for (const auto& v : impl_->voices) if (v.bell.active() || v.receiver.left) return true;
    return false;
}
std::size_t Carillon::activeModes() const noexcept {
    std::size_t n = 0;
    for (const auto& v : impl_->voices) n += v.bell.activeModes();
    return n;
}
} // namespace bellfoundry
