# Engineering A test report

Run ID ______ · UTC date ______ · Test lead ______ · Independent reviewer ______

[Configuration record](manifest.md) ______ · [Requirements](matrix.md) ______ ·
Evidence archive and SHA-256 index ______ · Prior stage approval ______

Select the evidence class per row. Use host simulation, linked image
emulation or physical measurement. Record open, blocked, failed or passed.
Blank fields confer no acceptance. Use one row per scenario and variant.

| Test ID and ICD decision | Preconditions and stimulus | Expected value and units | Measured value, uncertainty and evidence | Class and outcome | Operator and date |
|---|---|---|---|---|---|
| | | | | | |

| Timing, load and resource summary | Actual value and evidence |
|---|---|
| Boot IDs, peer discovery, reset and recovery times | |
| STOP request, submission, A4 SOF, A5 and A6 validation and local echo | |
| Worst short response, missed deadlines and lost control frames | |
| Sliding routine and burst peaks, errors, retries and uncovered intervals | |
| Per-route counters, queue high-water marks and minimum free stack words | |
| Rails, current, ripple, temperatures, RF floor and monitor silence | |
| File integrity, storage faults, commanded vs observed power and shutdown uncertainty | |

| Deviation or hold | Impact and scope | Owner and due date | Correction and retest ID | Evidence and disposition |
|---|---|---|---|---|
| | | | | |

Record the original evidence even after correction. Identify the exact
revisions and tests to repeat. Use [D13](../electrical.md#d13-revision-acceptance-and-sign-off)
for endpoint agreement and independent verification. Keep real names,
dates and decisions blank until confirmed. Update the corresponding ICD
worksheet with links to this run.

| Review scope | Name | Date | Decision, restrictions and evidence |
|---|---|---|---|
| Test operator | | | |
| Affected endpoint owners, one row each | | | |
| Independent evidence reviewer | | | |
| D13 coordinator, if applicable | | | |

A test record alone does not release fabrication, power-up, RF transmission
or flight. These require separate decisions.
