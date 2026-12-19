# Ground release manifests

These dated records identify the files and Yamcs assets audited
for each release. Use a manifest from the release you intend to verify.
See the [ground demo checklist](../DEMO.md) for current operations.

| Recorded release | Manifests |
| --- | --- |
| Yamcs 1.9.1 · 10-second initial PING timeout | [Flight `ember`](yamcs-flight-1.9.1.json) |
| Yamcs 1.9.0 · 1500-baud UHF profile trials, confirmation and rollback readback | [Flight `ember`](yamcs-flight-1.9.0.json) |
| Yamcs 1.8.0 · UHF transceiver configuration readback | [Flight `ember`](yamcs-flight-1.8.0.json) |
| Yamcs 1.7.1 · FULL UHF command defaults with 120 s listen / 60 s transmit | [Flight `ember`](yamcs-flight-1.7.1.json) |
| Yamcs 1.7.0 · UHF IHU fault history | [Flight `ember`](yamcs-flight-1.7.0.json) |
| Two-instance Yamcs · live audit, November 15, 2026 | [Flight `ember`](yamcs-flight-20261115.json) · [Serial `ember-bench`](yamcs-bench-20261115.json) |
| Two-instance Yamcs · fire-check 1.6.0 | [Flight `ember`](yamcs-flight-1.6.0.json) · [Serial `ember-bench`](yamcs-bench-1.6.0.json) |
| Two-instance Yamcs · dashboard cleanup | [Flight](yamcs-flight-dashboards-20261017.json) · [Bench](yamcs-bench-dashboards-20261017.json) |
| Two-instance Yamcs · initial split | [Flight](yamcs-flight-20261017.json) · [Bench](yamcs-bench-20261017.json) |
| Earlier Yamcs setups | [Shared deployment](yamcs-operational-20261017.json) · [Payload 1.3.0](yamcs-payload-1.3.0.json) · UHF [1.0.0](yamcs-uhf-1.0.0.json), [1.1.0](yamcs-uhf-1.1.0.json), [1.2.0](yamcs-uhf-1.2.0.json) |
| Bounded DBPSK receiver | [2.0.0](receiver-2.0.0.json) · [2.1.0](receiver-2.1.0.json) · [2.2.0](receiver-2.2.0.json) · [2.4.0](receiver-2.4.0.json) |
| Payload bench evidence | [Live validation record](payload-live-validation.json) |

## Yamcs 1.9.1 changelog

- Increased the [initial Yamcs `PING` timeout](../../docs/architecture/operations/yamcs-commands.md#ping-timing-and-boot-changes)
  from 5 to 10 seconds.
- Verified three spaced PINGs with UHF replies decoded at 1500 baud. Yamcs
  completed transactions 35–37 in 4.327, 4.625, and 5.913 seconds.
- Documented how to isolate a position-sensitive MMCX connection in the
  [radio configuration guide](../../docs/comms/radio_config.md#bench-troubleshooting-for-intermittent-uplink).
- Recorded the live mission database and Payload display changes for
  selectable detector profiles from PR #107.

## Verify Yamcs

From the repository root, compare the Pi's loaded mission database and display
assets against a recorded baseline. The serial bench instance uses its November 15
manifest. The flight manifest audits the loaded mission database and display assets.
The fingerprint excludes the Java handlers. Check their timing separately
with the [local regression tests](#test-yamcs-command-results).

```sh
python3 ground/yamcs/build_identity.py --url http://192.168.1.251:8090 \
  --instance ember --check ground/releases/yamcs-flight-1.9.1.json
python3 ground/yamcs/build_identity.py --url http://192.168.1.251:8090 \
  --instance ember-bench --check ground/releases/yamcs-bench-20261115.json
```

`MATCH` confirms the audited fingerprint. `DRIFT` means the deployed assets
differ from that snapshot. Use the [deployment guide](../yamcs/OPERATIONAL.md)
to check runtime paths and service health.

## Test Yamcs command results

From the repository root, use JDK 17, Maven 3.9 and Python 3. The first run
downloads dependencies. The tests generate the wire profile from the EMBER
dictionary and compile the handlers against Yamcs 5.13.0. They use a manual
clock and local command history without connecting to the Pi or transmitting.

```sh
mvn -f ground/yamcs/tests/pom.xml clean test
```

## Verify the bounded DBPSK receiver

Run from the root of the checkout used to receive packets.

```sh
python3 ground/bpsk/identity.py
python3 ground/bpsk/identity.py --check ground/releases/receiver-2.4.0.json
```

The first command prints the receiver version and file hashes. The second
compares them to the recorded 2.4.0 baseline. On the Pi, use
`systemctl show ember-fire-uplink --property=ExecStart --value` to see the
continuous UHF gateway's deployed entry point. The receiver manifests cover
the bounded `live.py` receiver.
