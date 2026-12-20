# Mechanical redistribution review

The first review covers the 47 candidates at eb54637 above main aa45e1e. The [new public assembly](PUBLIC-ASSEMBLY.md) has a separate [allowlist](interfaces/project-shapes.json) and is built in an empty document. Its named FCStd and four public previews are approved for publication. [Asset decisions](review.json) map all 47 candidates from the local migration. [Public hashes](assets.json) cover 20 files. Five additional inputs stay with the authorized operator. The remaining 22 are omitted. This is a publication decision based on available evidence, not legal clearance for every supplier or the existing repository.

## What is included

The EMBER scripts, board identities, nominal measurements, Rev C part construction blanks, programmatically modeled fasteners, camera cap blank, retention parts and provisional RBF feature model are project work. This assessment assumes the project can publish its own authored parts. The two block STEP files were rebuilt from the current source to replace earlier exports with different volumes. Supplier drawings used as dimensional references are not bundled. The repository CC0 dedication covers only rights the contributors can grant.

The [KiCad library exception](https://www.kicad.org/libraries/license/) covers designs and generated design files using its library data. Redistributing a library collection has separate attribution and share-alike requirements. Install standard libraries locally. Supplier models outside KiCad's library require their own terms.

## Local input checklist

Use [local-inputs.json](local-inputs.json) for exact paths and SHA-256 checks. Keep the root outside this checkout. The full build reads those paths directly. Nothing automatically downloads a supplier file or accepts a license.

| Input | Where it comes from and why it stays local |
|---|---|
| assembly/base/E1-Harness.FCStd | Existing EMBER E.1 harness study. It contains board solids, NVIDIA_P3767 and AmphenolIGES. This is an authored composite. The individual vendor downloads cannot recreate it. Restore the exact study from your authorized local archive. |
| interfaces/EPS-SDRB-M3.pcb.gz and interfaces/EPS-SDRB-M3.pro.gz | Frozen project and PCB from the SDRB-M3 variant. These are revision-specific engineering inputs. They are held for separate electronics review, not classified as vendor CAD. The board on main differs. |
| interfaces/radio/ADE-1-CD542.step | EasyEDA catalog C2942210, [Mini-Circuits ADE-1+](https://www.minicircuits.com/WebStore/dashboardPdf?model=ADE-1%2B). The archived model was oriented −90 degrees about Z and raised 0.11 mm. |
| interfaces/radio/ca256ff55a94470bbaadfefa2ee28430.step | EasyEDA catalog [C12710](https://www.lcsc.com/product-detail/C12710.html), SiTime oscillator for Y3 and Y4. |

The [EasyEDA terms](https://easyeda.com/page/legal) distinguish original user work from platform and third-party resources. No model-specific grant to republish either catalog file was established. Use the original authorized files for local builds. A new download, conversion or rotation can change its digest. Do not disable the check to substitute a different model.

## Embedded parts and download sources

- The [NVIDIA Jetson P3767 download](https://developer.nvidia.com/downloads/jetson-orin-nx-series-jetson-orin-nano-module-3d-cad-step-model) supplied P3767-pcba-envelop_20230310.stp. [NVIDIA Developer terms, restrictions (e)](https://developer.nvidia.com/legal/terms) require express product authorization for publication including public repositories. No overriding permission was identified.
- The [Amphenol RF 908-43200](https://www.amphenolrf.com/part/908-43200) IGES came from the [DigiKey model page](https://www.digikey.com/en/models/2643368?tab=mfr). The [website agreement](https://www.amphenolrf.com/en-us/about/user-agreement/) does not establish a model-specific redistribution grant for that download. Check the original supplier and download terms.
- Both [Samtec ESQ-126-39-G-D](https://www.samtec.com/products/esq-126-39-g-d) copies match the [CADENAS attribution and digest](../comms/kicad/lib/3dmodels/README.md). Their headers specify [CC BY-ND 4.0](https://creativecommons.org/licenses/by-nd/4.0/). Preserve credit and license with unchanged copies. Keep the cut-tail proxy, modified spacer and exports containing these adaptations local unless separately authorized. A format change alone is distinct from cutting geometry.
- The payload uses TE [2199230-4](https://www.te.com/en/product-2199230-4.html) and [2309413-1](https://www.te.com/en/product-2309413-1.html). [TE website terms](https://www.te.com/en/policies-agreements/terms-of-use-te-com.html) restrict redistribution of covered content. The original acquisition route of each repository file still needs confirmation. Obtain the applicable grant or replace it with an independently modeled envelope.

Keep the original full-detail assemblies, historical exploded models, populated board exports and their previews and drawings local. Hiding an object or converting a file can leave the model embedded. The historical Onshape parts and PrusaSlicer bundles are deferred pending source and embedded-content review. This does not establish that every deferred part is restricted.

## Existing main and next steps

[Existing STEP inventory](existing-step-review.csv) lists 36 paths already in main. This branch leaves those files and their history unchanged. Documentation of an envelope is evidence of design intent, not proof of a supplier license. Prioritize the TE connectors, SFW15R, SM141K10TF, FDMC and LTC models and populated exports. See the [payload](../payload_compute/Models.md) and [EPS](../eps/rev_b/Models.md) source notes.

The independent public stack uses EMBER shapes and dimensional proxies. Revalidate the board alignments, connector engagement and clearance results when changing those inputs. Never merge the private assembly history into a public branch. Removing a file in a later commit leaves earlier blobs reachable.
