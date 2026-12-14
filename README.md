# PulseGuard RT

A real-time vital-sign monitor demo running on **QNX 8.0** (QNX Everywhere,
non-commercial licence), built for the QNX Global Hackathon 2026,
category **Robotics & Medical**.

A high-priority `SCHED_FIFO` thread samples a simulated heart-rate signal
every 10 ms using absolute-deadline `clock_nanosleep`, measures period
jitter, and raises an alarm when the rate leaves the 50–120 bpm safe band.
A low-priority thread logs readings once per second. On exit the program
prints max/avg jitter and missed-deadline count — the numbers that show
why deterministic scheduling matters in medical and robotics systems.

## Build & run (QNX 8.0, QEMU x86_64 target)

Toolchain: QNX SDP 8.0, `qcc -Vgcc_ntox86_64`.

```sh
source ~/qnx800/qnxsdp-env.sh
qcc -Vgcc_ntox86_64 -O2 -Wall -o pulseguard src/main.c

# build a QEMU image and boot it
mkdir -p ~/qnxvm && cd ~/qnxvm
mkqnximage --type=qemu --arch=x86_64 --ssh-ident=$HOME/.ssh/id_ed25519.pub --build
mkqnximage --run=-h
scp pulseguard root@<qnx-ip>:/tmp/
ssh root@<qnx-ip> /tmp/pulseguard
```

## Host smoke test (Linux, no QNX needed)

```sh
gcc -O2 -Wall -o pulseguard src/main.c -lpthread -lm && ./pulseguard
```

## How it uses QNX

- `SCHED_FIFO` fixed-priority scheduling: sampler (prio 20) preempts logger.
- `ClockCycles()` / `SYSPAGE_ENTRY(qtime)` for the hardware cycle counter.
- Absolute-time `clock_nanosleep(TIMER_ABSTIME)` for drift-free periods.
- Built with the SDP 8.0 `qcc` toolchain and run on a QNX 8.0 QEMU image
  produced by `mkqnximage`.

## Licence

MIT
