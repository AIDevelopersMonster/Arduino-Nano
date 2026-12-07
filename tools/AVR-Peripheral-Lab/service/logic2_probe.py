"""Read-only local Logic 2 gRPC preflight; does not open COM or capture."""
from importlib.metadata import version
from saleae import automation
import sys
import serial
print("Python:",sys.executable)
print("pyserial:",serial.__version__)
print("logic2-automation:",version("logic2-automation"))
with automation.Manager.connect(address="127.0.0.1",port=10430,connect_timeout_seconds=5) as manager:
    print("Logic 2:",manager.get_app_info())
    devices=manager.get_devices(include_simulation_devices=False)
    real=[d for d in devices if not d.is_simulation]
    if len(real)!=1:
        raise SystemExit(f"Need exactly one physical Logic device; found {len(real)}")
    print("PHYSICAL DEVICE:",real[0].device_type)
    print("LOGIC2_API_PREFLIGHT_PASS")
