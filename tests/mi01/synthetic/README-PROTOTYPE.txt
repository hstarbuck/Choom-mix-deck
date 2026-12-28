CHOOM MI-01 ANALYZER PROTOTYPE
==============================

WHAT THIS IS
------------
A small Windows test executable that runs CHOOM's production BPM / beat-grid
analyzer against deterministic generated audio signals.

It includes:
- Six controlled baseline signals covering 85-174 BPM and multiple sample rates.
- Five adversarial signals: strong bass on beat two, missing downbeat kicks,
  syncopated offbeat bass, two seconds of leading silence, and gradual tempo drift.

The executable prints one JSON record per case and a final summary.

WHAT THIS IS NOT
----------------
This is not the CHOOM desktop application, not a new production analyzer, and
not a test of your music library or audio device. It does not open, modify, or
upload any of your audio files. All audio is generated in memory when the test
runs. No internet connection is needed.

HOW TO RUN
----------
1. Extract the downloaded prototype folder to a normal folder on your PC.
2. Double-click Run-CHOOM-Analyzer-Prototype.bat.
3. A console window displays the results and stays open until you press a key.
4. Read the per-case records and the summary at the bottom.

HOW TO READ THE RESULTS
-----------------------
- "actual_bpm" is the analyzer's measured tempo.
- "bpm_error" is the absolute difference from the generated signal's known
  average tempo.
- "downbeat_phase_error_sec" is the circular phase error, in seconds, measured
  against the known first downbeat and the four-beat bar.
- "confidence_score" is the analyzer's internal ranking-like score. It is not
  a probability.
- "pass" means the case is within 1 BPM and 120 ms of downbeat phase.
- "ci_gate": true marks the six controlled baseline cases. Those determine the
  executable's exit status. Adversarial cases are diagnostic and may report
  pass=false; that is useful evidence, not a crash or a failed launch.

IMPORTANT LIMITATION
--------------------
The generated signals are controlled test fixtures, not real commercial music.
Passing this prototype does not establish real-world BPM accuracy, genre
coverage, expressive timing performance, or DJ transition quality. The
adversarial outputs are intended to show where the current analyzer is strong
or weak so the next engineering decision is evidence-led.

This prototype is built from the audit branch:
audit/cross-language-workshop
It does not change the released CHOOM v0.1.4 build or the main branch.
