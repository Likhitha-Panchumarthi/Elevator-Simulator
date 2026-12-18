# Multithreaded Elevator Scheduling Simulator

OS project in C using POSIX threads, mutexes and semaphores.

## Build & run
    make                     # build
    make run                 # normal speed (1 s per floor)
    make fast                # 10x speed (good for demos)
    ./elevator_simulator 5   # custom speed 1-100
    make tsan                # ThreadSanitizer build (race check)

## Design (src/elevator_simulator.c, single file)
| Thread | Count | Job |
|---|---|---|
| Generator | 1 | Timestamps requests, puts them in main queue, `sem_post` to dispatcher |
| Dispatcher | 1 | Picks best elevator, pushes request to its queue, `sem_post` to it |
| Elevator | 3 | Sleeps on its semaphore, moves floor by floor, picks up / drops passenger |

**Scheduling:** nearest elevator -> fewer pending requests -> lower ID.

**Synchronization:** one mutex per elevator, one for the main queue, one for
stats, one for printing. Semaphores replace busy waiting. Shutdown: the
dispatcher sets each elevator's `done` flag and posts its semaphore, so
elevators finish remaining work and exit; `main` joins all threads and prints
the report.

`docs/` and `tests/` hold the project report, workflow notes and test cases.
