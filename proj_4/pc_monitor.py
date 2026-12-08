"""
PC System Monitor Sender -> JXL+ ESP32-S3 1.28" Round Display (proj_4)
Gui % CPU, % RAM, GB RAM, Nhiet do (C), % O dia, Toc do mang qua USB Serial.

Chay:
    pip install -r requirements.txt
    python pc_monitor.py
    python pc_monitor.py --port COM8
"""

import argparse
import subprocess
import time
import psutil
import serial
import serial.tools.list_ports


def find_esp32_port(preferred: str | None = None) -> str | None:
    if preferred:
        return preferred
    ports = list(serial.tools.list_ports.comports())
    # Uu tien ESP32-S3 Native USB (VID 0x303A)
    for p in ports:
        if p.vid == 0x303A:
            return p.device
    for p in ports:
        if p.device.upper() == "COM8":
            return p.device
    return None


def read_pc_temp() -> float:
    # 1. Thu doc nhiet do GPU NVIDIA qua nvidia-smi (khong can quyen Admin)
    try:
        out = subprocess.check_output(
            ["nvidia-smi", "--query-gpu=temperature.gpu", "--format=csv,noheader,nounits"],
            stderr=subprocess.DEVNULL,
            timeout=1.0,
            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0),
        )
        val = float(out.decode().strip().splitlines()[0])
        if 10.0 < val < 120.0:
            return val
    except Exception:
        pass

    # 2. Thu doc nhiet do qua PowerShell WMI (LibreHardwareMonitor / OpenHardwareMonitor / ACPI)
    try:
        ps_cmd = (
            "$t = 0; "
            "foreach ($ns in @('root\\LibreHardwareMonitor','root\\OpenHardwareMonitor')) { "
            "  try { $s = Get-CimInstance -Namespace $ns -ClassName Sensor -ErrorAction Stop | "
            "    Where-Object { $_.SensorType -eq 'Temperature' -and $_.Name -match 'Package|Core|CPU' } | Select-Object -First 1; "
            "    if ($s) { $t = [double]$s.Value; break } } catch {} }; "
            "if ($t -le 0) { try { $z = Get-CimInstance -Namespace root\\wmi -ClassName MSAcpi_ThermalZoneTemperature -ErrorAction Stop | Select-Object -First 1; "
            "  if ($z) { $t = ($z.CurrentTemperature / 10.0) - 273.15 } } catch {} }; "
            "Write-Output $t"
        )
        out = subprocess.check_output(
            ["powershell", "-NoProfile", "-Command", ps_cmd],
            stderr=subprocess.DEVNULL,
            timeout=2.0,
            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0),
        )
        val = float(out.decode().strip().splitlines()[-1])
        if 10.0 < val < 120.0:
            return val
    except Exception:
        pass

    return 0.0


def main():
    parser = argparse.ArgumentParser(description="Send Windows PC stats to ESP32-S3 Round Display")
    parser.add_argument("--port", default=None, help="COM port (vd: COM8). De trong de tu tim.")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--interval", type=float, default=0.8, help="Chu ky gui (giay)")
    args = parser.parse_args()

    print("=== ESP32-S3 PC System Monitor Sender ===")
    print("Nhan Ctrl+C de dung.")

    last_net = psutil.net_io_counters().bytes_recv
    last_net_t = time.time()
    cached_temp = 0.0
    last_temp_t = 0.0

    # Khoi dong bo dem CPU
    psutil.cpu_percent(interval=None)

    while True:
        port = find_esp32_port(args.port)
        if not port:
            print("[WAIT] Chua thay ESP32-S3 (VID 303A / COM8). Thu lai sau 2s...")
            time.sleep(2.0)
            continue

        try:
            print(f"[OK] Dang ket noi toi {port} @ {args.baud}...")
            with serial.Serial(port, args.baud, timeout=0.5) as ser:
                ser.dtr = True
                ser.rts = False
                time.sleep(0.5)
                print(f"[LIVE] Dang gui du lieu PC sang {port}!")

                while True:
                    cpu = psutil.cpu_percent(interval=None)
                    vm = psutil.virtual_memory()
                    ram_pct = vm.percent
                    ram_used = vm.used / (1024 ** 3)
                    ram_total = vm.total / (1024 ** 3)
                    disk_pct = psutil.disk_usage("C:\\").percent

                    now = time.time()
                    cur_net = psutil.net_io_counters().bytes_recv
                    dt = max(0.1, now - last_net_t)
                    net_kbps = max(0.0, (cur_net - last_net) / 1024.0 / dt)
                    last_net = cur_net
                    last_net_t = now

                    # Doc nhiet do moi 3 giay de giam tai CPU
                    if now - last_temp_t >= 3.0:
                        cached_temp = read_pc_temp()
                        last_temp_t = now

                    packet = (
                        f"S,{cpu:.1f},{ram_pct:.1f},{ram_used:.1f},"
                        f"{ram_total:.1f},{cached_temp:.1f},{disk_pct:.1f},{net_kbps:.1f}\n"
                    )
                    ser.write(packet.encode("ascii"))
                    print(
                        f"\rCPU:{cpu:5.1f}% | RAM:{ram_pct:5.1f}% ({ram_used:.1f}/{ram_total:.0f}GB) "
                        f"| TEMP:{cached_temp:4.1f}C | SSD:{disk_pct:4.1f}% | NET:{net_kbps:6.1f} KB/s   ",
                        end="",
                        flush=True,
                    )
                    time.sleep(args.interval)

        except KeyboardInterrupt:
            print("\nDa dung.")
            break
        except Exception as e:
            print(f"\n[WARN] Mat ket noi {port}: {e}. Thu lai sau 2s...")
            time.sleep(2.0)


if __name__ == "__main__":
    main()
