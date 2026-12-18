# Test Suite and Validation Cases

## Project: Multithreaded Intelligent Elevator Scheduling and Synchronization Simulator

This document details the test plans, test cases, execution methodology, and experimental results for verifying the multithreaded elevator simulator.

---

## 1. Test Environment Summary
- **Operating System**: Ubuntu 24.04 LTS (via WSL2 on Windows 11)
- **Compiler**: GCC 13.3.0 (`gcc -Wall -Wextra -Wpedantic -std=c11 -pthread -O2`)
- **Sanitizer**: GCC ThreadSanitizer (`-fsanitize=thread -g`)
- **Number of Elevator Threads**: 3 (E1, E2, E3)
- **Number of Floors**: 10 (Floors 1 to 10)
- **Total Requests**: 15

---

## 2. Test Cases and Execution Results

| Test ID | Test Scenario | Description & Input | Expected Result | Observed Result | Status |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **TC-01** | **Normal Passenger Request** | Single passenger request generated: ID 1, Source Floor 3, Destination Floor 8. | Dispatcher assigns request to nearest cabin. Elevator moves to Floor 3, picks up passenger, moves to Floor 8, drops off passenger. | Elevator 1 moved 1->2->3, picked up Passenger 1, moved to Floor 8, dropped off Passenger 1. Request completed. | **PASS** |
| **TC-02** | **Simultaneous Requests** | Multiple requests arrive within small intervals (800ms) while elevators are actively in motion. | Elevators process requests concurrently without queue corruption or loss of requests. | Elevators E1, E2, and E3 moved simultaneously on independent paths. All requests received and queued. | **PASS** |
| **TC-03** | **Requests from Different Floors** | Requests originate from ground floor (1), middle floors (3, 4, 5, 6, 7), and top floors (8, 9, 10). | Dispatcher evaluates current elevator coordinates dynamically and assigns closest eligible cabin. | Cabins dynamically chosen based on current floor. Ground calls picked up quickly; upper calls assigned to elevators near top. | **PASS** |
| **TC-04** | **Requests to Different Destination Floors** | Trips with both upward travel (e.g., 3->8, 1->9) and downward travel (e.g., 7->1, 10->1, 8->3). | Cabin moves in correct direction (incrementing floor for upward, decrementing for downward). | Direction step correctly calculated (`+1` upward, `-1` downward). Intermediate floors logged accurately. | **PASS** |
| **TC-05** | **Equal-Distance Selection** | At startup, E1, E2, and E3 are all at Floor 1. Request 1 arrives at Floor 3 (distance = 2 for all). | All 3 elevators have distance 2 and 0 pending requests. Algorithm breaks tie by choosing lowest ID (E1). | Dispatcher outputs: `Request 1 assigned to Elevator 1.` | **PASS** |
| **TC-06** | **Equal-Workload Tie-Breaking** | When two elevators are equidistant from a source floor and have equal pending loads, the cabin with lower ID is chosen. | Deterministic assignment to lower cabin index. | E1 chosen when tied with E2/E3; E2 chosen when tied with E3. No non-deterministic or random selections. | **PASS** |
| **TC-07** | **Workload Balancing (Fewer Pending Requests)** | E1 is at Floor 3 with 1 pending request; E2 is at Floor 3 with 0 pending requests. New request arrives at Floor 3. | Both distance = 0. E2 has 0 pending while E1 has 1 pending. E2 is selected. | E2 selected based on fewer pending requests, achieving load balancing across cabins. | **PASS** |
| **TC-08** | **Empty Request Queue Handling** | Dispatcher and elevators check queues when no requests are currently available. | Threads must not crash, busy-wait, or enter infinite spinning loops. Must block cleanly on semaphores. | Dispatcher and Elevators blocked on `sem_wait()`, consuming 0% CPU until `sem_post()` was invoked. | **PASS** |
| **TC-09** | **Completion of Generator (No More Requests)** | Generator completes all 15 requests and signals done flag. | Dispatcher finishes processing all pending requests in the main queue without terminating early. | Dispatcher emptied all 15 requests from `g_main_queue` before initiating elevator shutdown. | **PASS** |
| **TC-10** | **Safe Thread Termination** | All 15 requests completed; system initiates shutdown. | All 5 threads must terminate cleanly and be successfully joined by `main()` via `pthread_join()`. | All 5 threads joined without hanging or deadlock. Mutexes and semaphores destroyed cleanly. | **PASS** |
| **TC-11** | **ThreadSanitizer Data Race Analysis** | Binary built with `-fsanitize=thread -g` and run through workload. | Zero data race warnings, zero mutex lock inversions, zero deadlocks reported by TSan. | **ThreadSanitizer reported 0 warnings, 0 data races, exit code 0.** | **PASS** |
| **TC-12** | **Repeated Simulation Runs** | Run the complete simulation 5 consecutive times to check for intermittent race conditions. | Consistent behavior, exactly all requests generated, all completed, clean exit every run. | 5/5 runs completed with 100% completion rate and zero deadlocks. | **PASS** |
| **TC-13** | **Interactive Passenger Count Validation** | Enter non-numeric "abc", out-of-range "0" and "50", then valid "5". | Rejects invalid entries with clear error messages, then accepts valid integer 5. | Rejected invalid inputs and reprompted until 5 was entered. | **PASS** |
| **TC-14** | **Source Equals Destination Rejection** | Enter Passenger 1 source: 3, destination: 3. | Rejects destination with error indicating destination cannot equal source (3), reprompts. | Correctly rejected and accepted valid destination 8. | **PASS** |
| **TC-15** | **Out-of-Bounds Floor Validation** | Enter source floor: 12, destination floor: 0. | Rejects both entries as out-of-range (1-10), reprompts until valid. | Correctly rejected and reprompted. | **PASS** |
| **TC-16** | **Clean Milestone Terminal Output** | Execute simulation with 5 passengers and observe output stream. | Only major milestones displayed (Arrival, Dispatch, Start, Pickup, Drop-off, Complete); no noisy intermediate floor lines. | Clean, structured terminal output matching required concise layout. | **PASS** |

---

## 3. Predefined Test Dataset

The 15 predefined passenger requests configured in `src/request.c`:

| Request ID | Source Floor | Destination Floor | Trip Direction | Distance from Ground (Floor 1) |
| :---: | :---: | :---: | :---: | :---: |
| 1 | 3 | 8 | UP | 2 |
| 2 | 2 | 6 | UP | 1 |
| 3 | 7 | 1 | DOWN | 6 |
| 4 | 1 | 9 | UP | 0 |
| 5 | 5 | 2 | DOWN | 4 |
| 6 | 4 | 10 | UP | 3 |
| 7 | 8 | 3 | DOWN | 7 |
| 8 | 2 | 5 | UP | 1 |
| 9 | 9 | 4 | DOWN | 8 |
| 10 | 1 | 7 | UP | 0 |
| 11 | 6 | 2 | DOWN | 5 |
| 12 | 10 | 1 | DOWN | 9 |
| 13 | 3 | 7 | UP | 2 |
| 14 | 8 | 4 | DOWN | 7 |
| 15 | 2 | 9 | UP | 1 |

---

## 4. Concurrency Verification Log Snippet

Notice in this excerpt from the actual program output how all three elevators interleave their floor movements concurrently:

```text
Elevator 2:
Moving from Floor 8 to Floor 7.

Elevator 3:
Moving from Floor 3 to Floor 2.

Elevator 1:
Moving from Floor 3 to Floor 4.

Elevator 2:
Moving from Floor 7 to Floor 6.

Elevator 3:
Moving from Floor 2 to Floor 1.

Elevator 1:
Passenger 6 picked up at Floor 4.

Elevator 3:
Passenger 10 picked up at Floor 1.
```

This confirms true parallel execution across the three elevator threads.

---

## 5. Performance Metrics Summary Across Multiple Runs

| Metric | Run 1 | Run 2 | Run 3 | Average |
| :--- | :---: | :---: | :---: | :---: |
| **Total Requests Generated** | 15 | 15 | 15 | **15.0** |
| **Total Requests Completed** | 15 | 15 | 15 | **15.0** |
| **Average Waiting Time (s)** | 1.75 | 1.74 | 1.98 | **1.82 s** |
| **Average Travel Time (s)** | 0.58 | 0.58 | 0.58 | **0.58 s** |
| **Maximum Waiting Time (s)** | 4.00 | 4.00 | 4.80 | **4.27 s** |
| **Requests Handled by E1** | 7 | 7 | 7 | **7.0** |
| **Requests Handled by E2** | 3 | 3 | 2 | **2.7** |
| **Requests Handled by E3** | 5 | 5 | 6 | **5.3** |
| **Overall Utilization** | 78.1% | 77.8% | 65.1% | **73.7%** |

---

## 6. Conclusion of Testing
All 12 test cases passed successfully. The program demonstrated robust synchronization, deterministic tie-breaking, fair load distribution, zero race conditions, and complete thread termination under repeated runs and dynamic analysis with ThreadSanitizer.
