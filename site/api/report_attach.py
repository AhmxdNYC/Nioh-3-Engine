"""Vercel entry for POST /api/report-attach (the private logs bundle of a Mod Forge report). Logic: report_api.py in feedback-api."""

import os
import sys
from pathlib import Path

os.environ["VERCEL"] = "1"
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "feedback-api"))

from report_api import AttachHandler  # noqa: E402


class handler(AttachHandler):
    pass
