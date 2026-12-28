/*
 *  Workers.cpp
 *  openc2e
 */

#include "Workers.h"

#include "common/devenv.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <exception>
#include <mutex>
#include <thread>
#include <vector>

namespace Workers {

namespace {

struct Pool {
	std::mutex mutex;
	std::condition_variable wake, finished;
	std::vector<std::thread> threads;
	const std::function<void(size_t)>* work = nullptr;
	size_t items = 0;
	std::atomic<size_t> next{0};
	unsigned int round = 0, busy = 0;
	bool stop = false;
	std::exception_ptr failed;

	explicit Pool(unsigned int helpers) {
		for (unsigned int i = 0; i < helpers; i++)
			threads.emplace_back([this] { help(); });
	}
	~Pool() {
		{
			std::lock_guard<std::mutex> lock(mutex);
			stop = true;
		}
		wake.notify_all();
		for (auto& t : threads)
			t.join();
	}

	void take() {
		try {
			for (size_t i; (i = next.fetch_add(1)) < items;)
				(*work)(i);
		} catch (...) {
			next = items; // (the others stop after the one they are on)
			std::lock_guard<std::mutex> lock(mutex);
			if (!failed)
				failed = std::current_exception();
		}
	}

	void help() {
		unsigned int seen = 0;
		std::unique_lock<std::mutex> lock(mutex);
		while (true) {
			wake.wait(lock, [&] { return stop || round != seen; });
			if (stop)
				return;
			seen = round;
			lock.unlock();
			take();
			lock.lock();
			if (--busy == 0)
				finished.notify_one();
		}
	}

	void each(size_t n, const std::function<void(size_t)>& f) {
		{
			std::lock_guard<std::mutex> lock(mutex);
			work = &f;
			items = n;
			next = 0;
			failed = nullptr;
			busy = (unsigned int)threads.size();
			round++;
		}
		wake.notify_all();
		take();
		std::unique_lock<std::mutex> lock(mutex);
		finished.wait(lock, [&] { return busy == 0; });
		work = nullptr;
		if (failed)
			std::rethrow_exception(failed);
	}
};

thread_local bool t_inside = false; // (a call from within an item is done in place)

} // namespace

unsigned int count() {
	static const unsigned int n = [] {
		if (const char* e = devenv("OPENC2E_WORKERS"))
			return (unsigned int)std::clamp(atoi(e), 1, 64);
		// one core is left for the system and the sound; past eight, the
		// threads wait on each other more than they gain
		const unsigned int cores = std::thread::hardware_concurrency();
		return std::clamp(cores > 1 ? cores - 1 : 1u, 1u, 8u);
	}();
	return n;
}

void each(size_t n, const std::function<void(size_t)>& work) {
	if (n == 0)
		return;
	if (n == 1 || count() == 1 || t_inside) {
		for (size_t i = 0; i < n; i++)
			work(i);
		return;
	}
	static std::mutex oneAtATime;
	std::lock_guard<std::mutex> lock(oneAtATime);
	static Pool pool(count() - 1);
	const std::function<void(size_t)> marked = [&](size_t i) {
		struct Inside {
			bool was = t_inside;
			Inside() { t_inside = true; }
			~Inside() { t_inside = was; }
		} inside;
		work(i);
	};
	pool.each(n, marked);
}

} // namespace Workers
