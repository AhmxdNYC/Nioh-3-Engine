"""vds4_plug.py - plug a ViGEm virtual DS4 (USB VID 054C), hold it, unplug; print local times (board #747 hot-plug check).
    py -I tools/hidpoll747/vds4_plug.py [hold_s] [delay_s]"""
import datetime, sys, time
import vgamepad as vg
hold = float(sys.argv[1]) if len(sys.argv) > 1 else 3.0
delay = float(sys.argv[2]) if len(sys.argv) > 2 else 1.5
now = lambda: datetime.datetime.now().strftime("%H:%M:%S.%f")[:-3]
time.sleep(delay)
print("PLUG", now(), flush=True)
pad = vg.VDS4Gamepad()
pad.update()
time.sleep(hold)
print("UNPLUG", now(), flush=True)
del pad
time.sleep(1.0)
print("DONE", now(), flush=True)
