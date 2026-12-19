# Engineering A · Jetson health and graceful shutdown

This is an attended [D07 ground test](../../docs/interfaces/electrical.md#d07-payload-shutdown-and-recovery).
The default pair simulates the Linux poweroff step. **EPS remains read-only, RF
transmission stays inhibited and automatic cutoff is disabled in every build.**
A final reply covers application data only. The carrier has no independent
halt signal to the IHU. Record shutdown as **unconfirmed**.

## Exercise the default pair

1. Run the [IHU checks](../ihu/engineering_a/README.md#build-and-check) first.
   The linked ARM test runs the actual responder against emulated STM32
   registers and a mock poweroff callback. It needs no Jetson.
2. For a physical trial, first satisfy the ICD's D01, D05, D06, D10 and D11
   holds. Use the supervised, cooled P3767-0005 microSD build with verified
   non-Super 7 W mode, fan and no Wi-Fi. Provide independent supervision of
   the feed throughout. The [ground prototype package](../../hardware/payload_compute/review/ground-prototype/README.md#assembly-review)
   leaves **R53 unpopulated**. For the four-board bench, remove power and
   verify the extension from H1.1/3 to U22 and the R53 pads. Fit a 120 Ω
   resistor at R53 and verify it on the isolated carrier. Remove the
   temporary EPS plug when connecting the extension. Leave EPS R13
   unpopulated and both IHU termination links open. With the radio end
   terminated through JP1/R5, confirm approximately 60 Ω across the full
   unpowered trunk. Restore the EPS plug if the extension is removed.
   Leave CAN B inactive. Do not run the Pi installer, overlay, camera
   services or a second node 4 responder.
3. Export from the same clean Git revision as the IHU using
   `python3 firmware/payload/export.py /tmp/ember-payload-export`. Record the
   SHA and move the export to the Jetson. Configure native `can0` externally
   for Classical CAN at 500 kbit/s with the agreed timing. Check
   `ip -details -json link show can0`, driver echo and termination with an
   analyzer. Provide a private writable evidence directory on the intended
   storage and an accessible `/run/ember-payload/owner.lock` location.
4. From the export, run the foreground responder as an unprivileged user.
   Use the actual D04 revision and sole primary. The example assumes A at
   revision 1 and an existing private directory.

   ```sh
   python3 jetson.py --primary A --revision 1 --run-dir /data/ember/run-001
   ```

   Optionally supply `--temp-path` for a verified millidegree Celsius sensor.
   The responder uses one independent sampler with at most one outstanding
   space and temperature read. Continue polling while a local job runs.
   A missing, failed or stale storage measurement still blocks STOP.
   The responder has no camera command handler. Only trusted jobs admitted
   through `Work.admit` are covered. Use `work.write(relative_path, data)`
   for **every** result and metadata file. Supply bytes, an existing private
   parent directory and a new filename. The helper checks the write, flush,
   fsync and close on the original writer. A failed write remains latched
   even if the job catches the error. A job returning without a checked
   write fails. Raise on any other job error. External writers and detached
   jobs are unsupported. There is no flight or live camera release.
5. On the provisioned primary's UART, issue `payload ready`, then
   `probe payload`. Require the expected boot, identity and fresh layout 2
   health with `simulated=1 stop_enabled=1`. A Pi layout 1 report is diagnostic
   only. Send `payload stop` once. Observe `requested`, `accepted`, then
   `saved_reported` and the peer's `simulated` exit. UART snapshots can
   coalesce. Use the retained request, boot and millisecond timestamps plus
   an analyzer trace to verify ordering. The reported final time is the
   first complete, validated A6 at the IHU, independent of UART latency.
6. Record the terminal event before issuing `payload unready` and then
   `payload recover`. Recovery only clears the retained event. Leave the
   load supervised and review any unresolved state. Restart the foreground
   peer for a new boot and repeat readiness, discovery, identity and health
   before a new trial. Never retry a command automatically.

## Limits and failure behavior

The [primary](../ihu/engineering_a/README.md#can-a-schedule-and-bench-operation)
owns CAN A. Match D04 revision, A/B bit and journal slot, advancing discovery
nonce, primary boot, request, target boot and response type. CAN identifiers
and CRC provide correlation only. Use an isolated, trusted bench. A manual
transfer requires physical isolation, reprovisioning and matching settings
on all peers. B stays passive unless explicitly provisioned as sole primary.

- Node 4 answers targeted discovery, HELLO, firmware identity and 1 Hz status
  in order. Require a successful report within the previous 3 s on both
  ends. A failed poll clears IHU freshness. A frozen v2 uptime cannot refresh
  it. Re-probe after three misses or a failed HELLO or identity exchange.
- STOP uses its own filter, reassembly, response reservation and STM32 FIFO1.
  Each lane reserves one whole response and waits for a matching local echo
  before advancing, with at least 2 ms between fragments. Check the first
  request frame within 10 ms and complete A5 within 250 ms of submission.
  Polling EPS and radio continues independently. Timing still needs wire
  measurements under load. The IHU checks FIFO order even when A5 and A6
  were already queued together. A5 validation starts the observation
  deadline independently of the original request time.
- Each route has one additional slot for a correlated BUSY (type 7F,
  reason 05 hex). Finish the current packet first. Count further overflow
  as a drop. Keep the last completed request and reply per route within
  the session. Only exact duplicates can retrieve the cached reply. This
  never runs the action twice, refreshes permissions or extends a deadline.
  Ignore conflicting, malformed and unauthorized requests. The foreground
  responder exits after the terminal outcome without waiting for retries.
- A4 closes admission. After A5 transmission, drain any accepted job and
  [synchronize the files and directories](https://man7.org/linux/man-pages/man2/fsync.2.html)
  in the run tree, including the parent directory entry. Reject links,
  missing media and write or flush failures. Send a correlated error
  (`7F 0B`, type and reason) on worker failure if the link and budget
  permit it. Withhold A6. No timer initiates power removal.
- Only the first matching A6 after A5 is valid. The peer requires
  [SocketCAN driver confirmation](https://docs.kernel.org/networking/can.html#raw-socket-returned-message-flags)
  of the last A6 fragment before the local poweroff step. A timely final
  echo remains valid across a delayed scheduler tick. Process queued faults
  and authority changes before the single local attempt. This cannot prove
  receipt by the primary. A fault, broken session or missing confirmation
  can leave different observations on the two sides. A command already sent
  cannot be recalled. Record errors locally, keep the feed supervised and
  resolve any missing reply or uncertain outcome with an operator.
- The simulation observes the final reply for 15,000 ms after A5. The peer
  starts at its last A5 echo and the primary starts at complete validation.
  This exercise value is unqualified. Expiry leaves the IHU in `unknown`.
  Duplicates cannot extend it. The post-A6 delay remains **unset**. A loss
  of authority, bus fault or reset never triggers OFF, takeover or restart.
  Local electrical protection retains priority. Follow D07 discharge checks
  and local EPS clearance rules before any subsequent power application.

## Optional supervised Linux test

Only after bench approval, use a separate build directory with
`-DIHU_D07_LIVE_STOP=ON` and an explicitly selected
`-DIHU_D07_FINAL_MS=<milliseconds>` (1–60000). Use a clean export, confirm
the active 7 W mode locally and start the Jetson responder with
`--allow-poweroff --verified-7w --final-ms <same milliseconds>`. These are
operator declarations. The service does not change the power profile,
escalate privileges or install itself. Verify local systemd authorization.
The distinct UART command `payload stop live` can then request **one real
Linux poweroff**. The peer invokes `/usr/bin/systemctl --no-block poweroff`
once. Log and investigate failure locally. Never infer success from silence.

Keep EPS on. Align the first valid A6 with the Linux console, CAN trace,
SHUTDOWN_REQ*, POWER_EN, reset, I/O rail decay and current. Qualify file
integrity after reboot and repeat under the D07 workload and temperature
matrix. The final timeout, measured shutdown interval plus margin, off
thresholds and minimum off-time remain open. A separate change and review
would be required for any EPS switching.

## Provisional wire layout

Use the [CAN service dictionary](../../ground/ember/dictionary.json) and
[C validation](../comms_transport/payload_health.h). All integers are big
endian in the existing v1 envelope. No new ground packet or RF route exists.

| CAN A IDs (hex) | Types (hex) | Bodies |
| --- | --- | --- |
| 740 / 741 | 94 / 95 | Empty request. 28-byte status below. |
| 690 / 691 | A4 / A5 / A6 | 4-byte expected peer boot. Both 8-byte replies carry version 1, flags, two zero bytes and the same peer boot. |

V2 boot bit 31 is clear in simulation and set for a live peer. Randomize
the remaining bits on each responder start. Require matching simulation
flags on both replies. A5 flags are 01 hex for admission closed. A6 flags
are 0F hex for closed, drained, synchronized and poweroff next. Set bit 7
in both for simulation. Preserve the same origin and full request throughout.

| Offset | Status v2 |
| --- | --- |
| 0–3 | Version 2, node 4, state (1 idle, 2 busy, 3 stopping, 4 fault), detector profile (0 unreported) |
| 4–11 | Peer boot and daemon uptime in ms, both u32 |
| 12–15 | u32 flags, bits 0–9 for cameras ready, storage ready, worker, capture, writes, hot, inhibited, operator-verified 7 W, simulation and STOP capability |
| 16–23 | Free MiB (all ones unavailable) and completed local jobs, both u32 |
| 24–27 | Signed temperature in tenths of °C (−32768 unavailable), u16 fault (0 none, 1 storage unavailable, 2 job failed) |

Unasserted camera and temperature flags do not certify camera availability
or thermal margin. With no sensor configured the temperature is unavailable.
There is no physical halt, rail, feed-current or switch-state readback here.
