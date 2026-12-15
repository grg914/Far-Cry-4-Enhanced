# T106 — Isolate private NR metrics from vendor stdout
Owner report FC4-NeuralExecution-fb4272411447-c17bf17b.zip directly
inspected. T105 configured and compiled; four exits 0, no timeout,
all four terminal markers, each 11/12 parsed frames. Frame 7 output
record corrupted by NVIDIA preset text in every case, three with
missing/truncated numeric fields. Never infer the missing values.
New exclusive file fc4-nr-temporal-evidence.txt in each fresh private
case directory, opened before NGX, single writer shared by qualification
and backend, bounded ASCII records via WriteFile, terminal only after
successful backend shutdown, explicit flush and close. No stdout
fallback, no vendor log redirection, no game-path I/O. PowerShell
retains both original pipes, safety/exit/timeout gates and all metric
bounds; additionally requires the exact 62 ordered LF records from the
dedicated file, bounded 32 KiB, no reparse point. Partial trace retained
for diagnosis when readable; redacted evidence.txt included in ZIP.
Tests cover actual source parser and missing/truncated/noisy/oversize
file, exact ordered fixture. No fabricated repair of T105 data, no
change to NR reset policy or quality approval. Four fresh RTX cases
needed, but no repeat of unrelated Latewarp qualification.
Private Windows build and RTX run not performed here; CI pending.
