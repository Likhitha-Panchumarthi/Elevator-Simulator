# Project Workflow: Multithreaded Interactive Elevator Simulator

This document provides a clear, step-by-step explanation of how the Multithreaded Intelligent Elevator Simulator executes from startup to shutdown.

---

## High-Level Execution Timeline

```
Time --->
[Main Thread]    : Interactive Input ---> Init Sync ---> Spawn 5 Threads ------> Join All ---> Print Report ---> Cleanup
[Generator]      : Enqueue User Requests (with delays) ---> Set Done Flag ---> Exit
[Dispatcher]     : Wait Sem ---> Pop Request ---> Assign Best Elevator ---> Signal Elevator ---> [Repeat until done] ---> Exit
[Elevator 1]     : Wait Sem ---> Pop Work ---> Start Moving ---> Pickup ---> Drop-off ---> Complete ---> [Repeat] ---> Exit
[Elevator 2]     : Wait Sem ---> Pop Work ---> Start Moving ---> Pickup ---> Drop-off ---> Complete ---> [Repeat] ---> Exit
[Elevator 3]     : Wait Sem ---> Pop Work ---> Start Moving ---> Pickup ---> Drop-off ---> Complete ---> [Repeat] ---> Exit
```

---

## Detailed Step-by-Step Workflow

### Step 1: Interactive User Input & Validation (`main.c` -> `request.c`)
1. When launched, `main()` calls `get_user_input()`.
2. Displays:
   ```text
   MULTITHREADED INTELLIGENT ELEVATOR SIMULATOR

   Enter the number of passenger requests: 
   ```
3. Validates that the number of passengers is an integer between **1 and 30**. If invalid or non-numeric, reprompts cleanly.
4. For each passenger (1 to $N$):
   - Prompts for `source floor (1-10)`. Validates input range.
   - Prompts for `destination floor (1-10)`. Validates input range and verifies that `destination != source`.
   - Stores each valid pair in `g_user_requests[i]`.
5. Sets global count `g_total_requests = N`.

---

### Step 2: Synchronization Initialization (`synchronization.c`)
1. `init_simulation_sync()` is called:
   - Initializes mutex for serialized console output (`g_print_lock`).
   - Initializes mutex for lifecycle control flags (`g_control_lock`).
   - Initializes mutex for simulation performance statistics (`g_stats.lock`).
   - Initializes the circular queue for incoming requests (`g_main_queue`) and its mutex.
   - Initializes the dispatcher semaphore (`g_request_sem = 0`).
   - For each elevator (E1, E2, E3):
     - Sets starting floor to Floor 1 (Ground Floor).
     - Sets state to `ELEVATOR_IDLE`.
     - Initializes its private assigned queue (`assigned_queue`).
     - Initializes its private notification semaphore (`notify_sem = 0`).
     - Initializes its state mutex (`lock`).
2. Records simulation start timestamp (`sim_start_time`).
3. Prints the simulation section separator:
   ```text
   ========== ELEVATOR SIMULATION ==========
   ```

---

### Step 3: Thread Spawning (`main.c`)
`main()` invokes `pthread_create()` to launch 5 independent POSIX threads:
- **3 Elevator Threads**: Running `elevator_thread()` with IDs 0, 1, and 2.
- **1 Central Dispatcher Thread**: Running `dispatcher_thread()`.
- **1 Passenger Request Generator Thread**: Running `request_generator_thread()`.

All 5 threads execute concurrently under the operating system's thread scheduler.

---

### Step 4: Passenger Request Generation (`request.c`)
1. The Generator thread runs a loop over the $N$ user-specified requests.
2. For each request:
   - Sets unique `id` ($1$ to $N$), `source_floor`, and `destination_floor`.
   - Records the high-resolution arrival timestamp (`arrival_time`).
   - Locks `g_main_queue.lock`.
   - Inserts the request into `g_main_queue`.
   - Unlocks `g_main_queue.lock`.
   - Atomically updates `g_stats.total_generated`.
   - Prints the concise passenger arrival notice:
     ```text
     Passenger 1: Floor 2 -> Floor 8
     ```
   - Calls `sem_post(&g_request_sem)` to notify the dispatcher that a new request has arrived.
   - Sleeps for `REQUEST_ARRIVAL_MS` (e.g., 800ms) to simulate realistic arrival spacing.
3. Once all $N$ requests are generated:
   - Sets lifecycle flag `s_generator_done = 1` via `set_generator_done()`.
   - Calls `sem_post(&g_request_sem)` to wake the dispatcher if it was waiting.
   - Exits cleanly by returning `NULL`.

---

### Step 5: Central Dispatcher Execution (`dispatcher.c`)
1. The Dispatcher thread enters a loop waiting on `sem_wait(&g_request_sem)`.
2. When the semaphore is posted, the dispatcher wakes up:
   - Pops a request from `g_main_queue` in a thread-safe critical section.
   - If a request is retrieved:
     - Calls `select_best_elevator(req.source_floor)`.
     - Evaluates all 3 elevators using the **Load-Aware Nearest-Elevator Algorithm**:
       1. Calculates distance: $| \text{current\_floor}_i - \text{source\_floor} |$.
       2. Inspects pending requests: `g_elevators[i].pending_requests_count`.
       3. Picks elevator with minimum distance.
       4. Breaks ties by choosing the elevator with fewer pending requests.
       5. Breaks remaining ties by picking the lower elevator ID (E1 < E2 < E3).
     - Prints:
       ```text
       Dispatcher:
       Request 1 assigned to Elevator 2.
       ```
     - Locks the chosen elevator's mutex (`g_elevators[chosen].lock`).
     - Inserts the request into `g_elevators[chosen].assigned_queue`.
     - Increments `g_elevators[chosen].pending_requests_count`.
     - Unlocks the elevator's mutex.
     - Calls `sem_post(&g_elevators[chosen].notify_sem)` to wake up that specific elevator cabin.
3. The dispatcher checks if all requests have been dispatched (`is_generator_done() && queue_is_empty(&g_main_queue)`).
4. If true:
   - Sets `s_shutdown_requested = 1` via `set_shutdown_requested()`.
   - Posts `notify_sem` for all elevators so any idle elevator wakes up and exits.
   - Exits thread cleanly.

---

### Step 6: Elevator Cabin Execution (`elevator.c`)
Each elevator thread runs an event-driven loop:
1. Calls `sem_wait(&ev->notify_sem)`. The cabin sleeps with 0% CPU consumption until work is assigned.
2. Wakes up and locks its private mutex (`ev->lock`).
3. Extracts the next request from its `assigned_queue`.
4. Unlocks `ev->lock`.
5. **If a request was found**:
   - Records trip start time.
   - **Phase A: Start & Move to Source**:
     - Prints elevator starting location:
       ```text
       Elevator 2:
       Starting from Floor 1.
       ```
     - Moves floor-by-floor silently (without terminal clutter), updating `current_floor` in memory under `ev->lock`.
   - **Phase B: Passenger Pickup**:
     - Sets state to `ELEVATOR_PICKING_UP`.
     - Records `pickup_time`.
     - Computes passenger waiting time: `pickup_time - arrival_time`.
     - Prints pickup notice:
       ```text
       Elevator 2:
       Passenger 1 picked up at Floor 2.
       ```
     - Simulates passenger boarding delay (`DOOR_DELAY_MS`).
   - **Phase C: Move to Destination Floor**:
     - Moves floor-by-floor silently toward destination floor, updating `current_floor` in memory.
   - **Phase D: Passenger Drop-off & Completion**:
     - Sets state to `ELEVATOR_DROPPING_OFF`.
     - Records `dropoff_time`.
     - Computes passenger travel time: `dropoff_time - pickup_time`.
     - Prints drop-off and request completion notices:
       ```text
       Elevator 2:
       Passenger 1 dropped at Floor 8.

       Request 1 completed.
       ```
     - Simulates door open/close delay (`DOOR_DELAY_MS`).
   - **Phase E: Local & Global Metric Updates**:
     - Updates elevator struct: decrements `pending_requests_count`, increments `requests_completed`, accumulates `active_time_sec`, and sets state back to `ELEVATOR_IDLE`.
     - Updates global stats under `g_stats.lock`: increments `total_completed`, adds waiting and travel times, and updates `max_waiting_time`.
6. **If no request was found in the queue**:
   - Checks if `is_shutdown_requested()` is true.
   - If true and queue is empty, breaks out of the loop and terminates.

---

### Step 7: Thread Joining & Termination (`main.c`)
1. The main thread invokes `pthread_join()` for:
   - Generator thread: ensures all user requests were generated.
   - Dispatcher thread: ensures all requests were assigned.
   - Elevator threads (E1, E2, E3): ensures all cabins finished their assigned trips.
2. No threads remain running, and no requests are abandoned.

---

### Step 8: Performance Analytics & Reporting (`main.c`)
1. `display_performance_metrics()` outputs the clean, presentation-friendly report:
   ```text
   =========================================

   ========== PERFORMANCE REPORT ==========

   Total Requests: 5
   Completed Requests: 5
   Average Waiting Time: 1.04 seconds
   Maximum Waiting Time: 2.19 seconds
   Average Travel Time: 0.59 seconds
   Total Simulation Time: 3.22 seconds

   Elevator Utilization:
     Elevator 1: 3 requests handled | Active: 3.22 s | Utilization: 99.96%
     Elevator 2: 2 requests handled | Active: 2.11 s | Utilization: 65.51%
     Elevator 3: 0 requests handled | Active: 0.00 s | Utilization: 0.00%

   =========================================
   ```
2. Calls `destroy_simulation_sync()` to destroy all mutexes and semaphores cleanly.
3. Program terminates with status `0` (`EXIT_SUCCESS`).
