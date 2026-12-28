/*
 *  Workers.h
 *  openc2e
 *
 *  Work shared out over the processor's cores (2026-12-28): Workers::each
 *  calls a function once for each of n items, on several threads, and comes
 *  back when all are done. The calling thread does its share.
 *
 *  What is given to it must only read what the threads share, and write only
 *  what belongs to its own item. The order items are done in is not fixed, so
 *  nothing may depend on it (no random numbers from a shared source, no
 *  messages, no scripts).
 *
 *  OPENC2E_WORKERS=n (developer aid) sets how many threads work at once; 1
 *  does everything on the calling thread, in order.
 */

#pragma once

#include <cstddef>
#include <functional>

namespace Workers {

unsigned int count(); // threads that work at once, the calling one included
// (an exception from an item is passed on once every thread has stopped)
void each(size_t n, const std::function<void(size_t)>& work);

} // namespace Workers
