# Provenance

`sessions.tsv` lists every agent session that produced commits, one row per
session (CLEANROOM.md, "Records"). `uv run tools/record_session.py` adds rows;
don't edit them by hand.

A research session's log contains decompiled output, so only its SHA-256 is
here; the person in the row keeps the log. An implementation session's log
may be attached to its pull request.
