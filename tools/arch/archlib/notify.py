"""notify.py - one desktop notification with what the OS already has: a Windows toast through PowerShell, notify-send, osascript.
The text travels in environment variables, never inside a command line."""
import os
import shutil
import subprocess
import sys

from .tree import NO_WINDOW

TOAST = r"""
$ErrorActionPreference = 'Stop'
[void][Windows.UI.Notifications.ToastNotificationManager, Windows.UI.Notifications, ContentType = WindowsRuntime]
$x = [Windows.UI.Notifications.ToastNotificationManager]::GetTemplateContent([Windows.UI.Notifications.ToastTemplateType]::ToastText02)
$t = $x.GetElementsByTagName('text')
[void]$t.Item(0).AppendChild($x.CreateTextNode($env:ARCH_TITLE))
[void]$t.Item(1).AppendChild($x.CreateTextNode($env:ARCH_TEXT))
$n = New-Object Windows.UI.Notifications.ToastNotification $x
if ($env:ARCH_DRY -ne '1') {
  $id = '{1AC14E77-02E7-4E5D-B744-2EB1AE5198B7}\WindowsPowerShell\v1.0\powershell.exe'
  [Windows.UI.Notifications.ToastNotificationManager]::CreateToastNotifier($id).Show($n)
}
Write-Output $x.GetXml()
"""


def command():
    if os.name == "nt":
        ps = shutil.which("powershell")
        return [ps, "-NoProfile", "-NonInteractive", "-Command", TOAST] if ps else None
    if sys.platform == "darwin":
        return ["osascript", "-e", 'display notification (system attribute "ARCH_TEXT") with title (system attribute "ARCH_TITLE")']
    ns = shutil.which("notify-send")
    return [ns, "-a", "Nioh 3 architecture"] if ns else None


def send(title, text, dry=False, wait=False):
    """True when a notifier was started. Off with ARCH_NOTIFY=0. Never raises: the terminal line is always there as well."""
    cmd = command()
    if not cmd or (os.environ.get("ARCH_NOTIFY") == "0" and not dry):
        return False
    if cmd[0].endswith("notify-send"):
        if dry:
            return True
        cmd = [*cmd, "--", title, text]
    env = dict(os.environ, ARCH_TITLE=title[:120], ARCH_TEXT=text[:400], ARCH_DRY="1" if dry else "0")
    try:
        p = subprocess.Popen(cmd, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE if wait else subprocess.DEVNULL,
                             stderr=subprocess.STDOUT if wait else subprocess.DEVNULL, creationflags=NO_WINDOW)
        if wait:
            out = p.communicate(timeout=60)[0].decode("utf-8", "replace")
            return out if p.returncode == 0 else False
        return True
    except (OSError, subprocess.SubprocessError):
        return False
