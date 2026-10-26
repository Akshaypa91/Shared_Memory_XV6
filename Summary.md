# xv6 Shared Memory: Implemented and Not Implemented

## Implemented

### system v shared memory
- `shmget`: create or look up a segment by key, `IPC_CREAT`, `IPC_EXCL`, `IPC_PRIVATE`; size rounded up to whole pages; size 0 and sizes above 16 pages refused; asking for a bigger size than an existing segment refused.
- `shmat`: attach at a kernel-chosen address or at an address the caller picks (must be page aligned, inside the window, and unused); `SHM_RDONLY` supported; the same segment can be attached more than once.
- `shmdt`: detach by address; detaching twice or detaching an address that was never attached fails.
- `shmctl`: `IPC_STAT`, `IPC_SET` (mode) and `IPC_RMID`; `IPC_RMID` on an attached segment only marks it for deletion, and it is destroyed when the last attach goes away; the key can be reused straight after removal.
- Stale ids are rejected (id = slot + 16 times a counter, so a reused slot gets a new id).
- Fork: the child gets the same attaches, pointing at the same physical pages.
- Exit, exec and a failed fork release their attaches cleanly, so no pages are leaked.

### Tools
- `ipcs`: lists the segments in the shared memory table.
- `ipcrm`: removes a segment by id.
- `shminfo` system call that feeds `ipcs`.

### Heap allocation and defragmentation
- Best-fit placement: a new attach goes into the smallest gap that is big enough.
- `shmdefrag`: report mode (what would move) and compact mode (slide segments down to remove gaps).
- Compaction never moves an attach that the caller placed at a fixed address; data survives the move; rolls back if a move fails.

### POSIX shared memory
- `shm_open`: create or open a named object (`/name`, leading slash, at most 31 characters in all), `O_CREAT`, `O_EXCL`, `O_RDWR`, `O_RDONLY`.
- `ftruncate`: grow (new pages are zeroed, all or nothing) and shrink; maximum 64 KB.
- A resize that changes the page count is refused while someone has the object attached.
- Objects are reached through ordinary file descriptors (`FD_SHM` file type) and survive until removed and no longer in use.
- Failed `shm_open` leaves no orphan object (file and descriptor are reserved first).
- Both APIs share one table, so a POSIX object can be attached with `shmat` and removed with `shmctl(IPC_RMID)`.

## Not implemented

- Synchronisation (locks or semaphores between processes): dropped by the faculty, only the table lock inside the kernel exists.
- `shm_unlink`: POSIX objects are removed through `shmctl(IPC_RMID)` instead.
- `mmap`: segments are mapped with `shmat`, not with a POSIX `mmap` call.
- `read` and `write` on a shared memory descriptor: refused on purpose; use `shmat` to reach the bytes.
- Resizing by a different page count while the object is attached.
