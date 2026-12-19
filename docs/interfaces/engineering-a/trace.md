# CAN A and UART trace analysis

The [analyzer](../../../firmware/ihu/tests/qualification/trace.py) reads
files only. Start with the simulated pair from the [offline runner](README.md).
The generated UART excerpt uses the simulated IHU clock and has no measured
stack margin. The zero offset and uncertainty apply only to that example.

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
| `max_first_to_last_sof_us` | Largest first request SOF to last reply fragment SOF per route. STOP ends at A5. This is a lower bound on total latency. Independently compare scheduled release and full validation for the 250 ms limit |
| `stops` | Join by primary boot, peer boot and full request. Compare submission to A4 SOF (≤10 ms), A5 validation (firmware expires at 250 ms) and A5-to-A6 interval against the selected observation budget. A6 covers application data only |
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
