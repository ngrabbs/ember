# CAN A and UART trace analysis

The [analyzer](../../../firmware/ihu/tests/qualification/trace.py) reads
files only. Start with the simulated pair from the [offline runner](README.md).
The generated UART excerpt uses the simulated IHU clock and has no measured
stack margin. The zero offset and uncertainty apply only to that example.

Use the default simulation-only IHU and Jetson builds. Live boot IDs,
live STOP, a supervised image or a different observation budget require
review. The analyzer compiles the repository's [C health checks](../../../firmware/ihu/tests/qualification/health.c)
in a temporary directory with the host C11 compiler. It links no hardware
driver or power command implementation. Run from the trusted checkout.

```sh
python3 -m firmware.ihu.tests.qualification.trace ../ea-quick/simulated.csv \
  --boot 4096 --uart ../ea-quick/simulated.log --offset-us 0 --uncertainty-us 0
```

For recorded data use a separate file per primary boot, one continuous
capture from before discovery through the final result, with both directions,
discovery and background traffic. Keep unmodified original files. Split
the capture at clock discontinuities or TIM2 wrap. Export these columns in
order. The following rows illustrate formatting only.

```csv
time_us,can_id,data,source
750000,700,0101000100001000,ihu_a
752000,701,010100010000002a,eps
```

- `time_us` is a nonnegative integer CAN start-of-frame time in microseconds
  on one monotonic timeline. Timestamps at driver delivery, UART print or
  end of frame do not establish the SOF deadline.
- `can_id` is the standard identifier in hex and `data` is zero to eight
  bytes in wire order, two hex digits per byte. Preserve observed errors as
  `ERROR` rows with empty data. Include every retransmission. Record any
  extended, RTR, FD, missing or filtered traffic separately as a failed
  capture condition. Do not silently normalize those into standard frames.
- Use `ihu_a`, `ihu_b`, `eps`, `radio` or `payload` only with independent
  transmitter evidence such as a simultaneous TXD trace. Use `?` otherwise.
  IDs alone cannot prove a silent monitor or identify the transmitter.
- Pass the primary's actual decimal or 0x-prefixed boot to `--boot`. Supply
  plain primary UART lines with no logger prefixes to `--uart`. Preserve
  complete D04/D07/D08/D09/D12 snapshots. Treat raw UIDs as private.
  Missing reports or censored intervals leave the affected checks open.

## Health and validation evidence

For the optional `--releases releases.csv` input, use independently
instrumented scheduled release times in the same TIM2 ticks as the primary
UART. The stock UART provides validation times only. Keep the original
capture and identify any instrumented build. Use decimal numbers, the full
request number and route name `eps`, `radio` or `payload`. For example

```csv
primary_boot,peer_boot,route,request,release_ms
4096,42,eps,16,8000
```

Match one release to a complete exchange and a fresh D12 sample with the
same boot pair, route and full request. Validation at 250 ms is late.
An absent release or missing UART snapshot leaves that interval unverified.
Record suppressed polls separately. Never substitute first SOF for release.

Check both allowed radio timing profiles, muted first health, subsequent
RX and the three-second lease. A repeated controller sequence or frozen
Jetson uptime cannot renew health. EPS quality screening uses the measured
wire span in whole milliseconds. Queue and validation delays can further
age a sample. Check the actual UART qualities independently. The first
same-boot EPS reconnect report only establishes a baseline.

## Clocks and results

Use a shared time reference or independently measured markers on both
timelines throughout the run. Record how offset, drift, quantization and
instrument uncertainty were bounded. The mapping is
`CAN time (µs) = IHU time (ms) × 1000 + offset_us`. Supply both
`--offset-us` and `--uncertainty-us` only when this mapping holds with
the stated worst-case error. Without it, SOF timing is unverified. The
UART `first_tx_ms` is software observation of completion and is never
used as the first bit. A threshold-straddling interval stays unverified.

| JSON evidence | Interpretation |
|---|---|
| `frames_by_id`, `peer_boots`, `completed` | Counts by route, discovery boot observations and completed packet exchanges. Check the physical assignment separately |
| `health_polls` | Health request counts, last request SOF and largest start-to-start gap per peer. Compare with the scheduled 1 Hz and documented skips |
| `eps_last` | Most recent screened controller, U7 and U6 qualities and observed age estimates. A completed transport exchange alone does not establish valid measurements |
| `interrupted_polls` | Partial status query consistent with STOP preemption. Review the trace and scheduler evidence. Other incomplete packets remain findings |
| `uart.health_timing`, `uart.load_maxima` | Counts of within-bound, late and unverified health exchanges by route, plus observed peaks and excess counters from the primary |
| `max_first_to_last_sof_us` | Largest first request SOF to last reply fragment SOF per route. STOP ends at A5. This is a lower bound on total latency. Independently compare scheduled release and full validation for the 250 ms limit |
| `stops` | Join by primary boot, peer boot and full request. Check `sof_10ms`, `accept_timing` (under 250 ms) and `final_timing` (under 15,000 ms in simulation). A6 covers application data only. Without UART, wire evidence may expose lateness but cannot verify validation deadlines |
| `routine_1s`, `total_100ms` | Sliding half-open windows, 135 bits per observed frame at 500 kbit/s. Routine excludes STOP. Review above 185/74 frames or 5%/20%. This estimate cannot replace instrumented utilization and error analysis |
| `uart` | Minimum observed CAN/console stack free words and per-route maxima for cumulative counters and queue high-water marks. Shared maxima must not be summed across routes |
| `findings`, `examples` | Counts and first twenty examples. UART findings reflect snapshots, not individual on-wire events. Keep the raw trace for diagnosis |

Exit 0 means no screened finding, 1 means review findings and 2 means invalid
input. A partial file can lack entire exchanges. Check the expected node
list, rates, actual durations, sample quality, D04 journal, application
status, deadline evidence and clock uncertainty independently. The analyzer
screens the read-only bench profile, so A2/A3 and camera commands are
flagged even when copied from a permitted offline stress test. Neither
CAN status nor a clean report proves RF silence or actual power state.
