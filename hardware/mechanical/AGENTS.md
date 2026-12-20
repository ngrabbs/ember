# Mechanical publication boundary

Read REDISTRIBUTION.md. Keep vendor downloads, generated files, mixed models and private branches outside public commits. Do not merge the original full migration history. Check every newly reachable commit and its blobs before publication. Record evidence before extending the asset list.

Run python3 tools/verify.py and ./Parts.command for public geometry. For the independent public stack, run ./Public.command and review PUBLIC-ASSEMBLY.md. Keep its project-shapes.json allowlist and public-assets.json checksums current. Only the reviewed public FCStd and its four previews are intended for publication. For private full assembly changes use the private inputs and ./Refresh.command. Check the four KiCad renders, model warnings, color transfer and verified.log. Keep PCB model paths stable and follow the root KiCad policy.
