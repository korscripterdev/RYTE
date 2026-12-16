# CLI discovery and stream handling

The existing Qt asynchronous runner remains the common backend for the Agent Workspace and
collaboration debate. This change reduces local discovery/parsing/event overhead; it does not
change account authentication, requested models, permission settings or provider inference speed.
It adds no external runtime package and no automatic paid warm-up request.

- Executable discovery caches up to 64 candidate lists under the current PATH. Successful entries
  expire after three seconds; misses after one second. A cached file is checked for existence and
  execute permission. PATH changes, working directory changes with relative PATH entries, explicit
  Connect Account / Check Connection and install/login completion invalidate cached data. New
  higher-priority binaries are discovered on expiry or refresh. Cache access is mutex-protected.
- The stream parser scans only newly received bytes for line endings. Complete lines are borrowed
  through QByteArrayView during synchronous JSON parsing; fragmented lines are assembled once.
  Oversized events fail at the 2 MiB boundary and parsing does not resume in the middle of the event.
- Small stdout bursts are collected over a 16 ms frame interval. Ordinary drains read at most
  64 KiB per event-loop turn; further buffered data is scheduled without blocking UI input. Final
  exit drains all remaining stdout before `finished`, with no pending timer entering a new request.
- Stop, timeout and early cancellation still kill the owned process tree. Each request still
  starts a CLI process; persistent CLI-server protocols are not implemented by this optimization.

## Measurements

macOS ARM64, Qt 6.11.2, `clang++ -O2`, five fresh-process runs per binary, median milliseconds.
Both binaries used the same workload, PATH and compiler settings; Claude was installed on PATH.
The “before” binary was compiled before editing the implementation. No provider was invoked.

| Workload | Before | After |
| --- | ---: | ---: |
| Missing CLI lookup, 500 calls | 110.8780 ms | 1.4652 ms |
| Installed Claude lookup, 500 calls | 12.8066 ms | 5.9173 ms |
| 512 KiB JSON event in 32-byte fragments, three events | 197.8240 ms | 3.4055 ms |

These synthetic workloads isolate lookup and fragmentation overhead. They do not measure model
latency, end-to-end chat speed or remote collaboration latency. Timing depends on filesystem,
PATH length, hardware and system load. Functional tests assert correctness rather than timing.

`tests/bench_cli.cpp` reproduces the workload. After building `tst_agentworkspace`, on macOS/Linux
with Qt pkg-config metadata available:

```sh
clang++ -O2 -std=c++20 -fPIC -Isrc tests/bench_cli.cpp \
  src/ai/AiCli.cpp src/core/Env.cpp src/ai/AgentWorkspaceData.cpp \
  build/Darwin/release/tests/tst_agentworkspace_autogen/*/moc_AgentWorkspaceData.cpp \
  $(pkg-config --cflags --libs Qt6Core Qt6Concurrent) -o /tmp/ryte-cli-bench
/tmp/ryte-cli-bench
```

Use the platform’s actual build directory. The installed-lookup row assumes `claude` exists; the
benchmark never executes it. The benchmark is optional and is not a wall-clock assertion in CTest.

Regression coverage includes negative-cache expiry, install refresh, deletion, PATH and relative
working-directory changes, fragmented UTF-8/large events, oversized input, output larger than one
read batch, immediate runner reuse, process cancellation and real mock CLI collaboration.
