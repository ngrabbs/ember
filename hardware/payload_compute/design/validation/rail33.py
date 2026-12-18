"""Reproduce the PAYLOAD 3.3 V sensitivity estimates in ThreeVolt.md.

Run with Python 3. No external dependencies. Values describe a particular
board revision. Transfer resistances below are inputs from the sheet solve,
not geometry extracted by this script. Nothing here modifies the PCB.
"""
from math import log, sqrt


def divider(vref, tolerance):
    """Opposite fractional errors on R24 and R25."""
    return vref * (1 + 3.16 * (1 + tolerance) / (1 - tolerance))


NOM = divider(0.8, 0)
LOW = divider(0.784, -0.001)
HIGH = divider(0.816, 0.001)
FLOOR = 3.135  # Provisional screen only, pending PCIe card limits.
# Hot mV/A, 0.1 mm mesh. Wi-Fi feed response to sink currents at
# U6, CAN and one of three cameras. Cameras have the same transfer to U6.
TRANSFER = (11.9989, 10.6434, 10.5483)
# 0.08 mm mesh for AON (source to U19 minus source to feedback).
AON = (5.6409 - 0.8861) / 2.5
INPUT = 0.7648  # mV/A at U6.2 from the two input vias
FAR = 7.5861  # mV/A at far pair, equal split between the four terminals


def socket(wifi, reserve, cameras, u6, u19=6, copper=1, supply=LOW):
    """V at J1.2/4 referred to regulator ground, mOhm, A, V."""
    total = wifi + reserve + cameras
    plane = sum(k * i for k, i in zip(TRANSFER, (wifi, reserve, cameras)))
    loss_mv = (AON * total + plane + (INPUT + FAR) * wifi) * copper
    return supply - (loss_mv + u19 * total + u6 * wifi) / 1000


def main():
    falling = 3.07 * 1.015
    rising = falling * 1.025
    print('CCM nominal, initial low/high, 100 K sensitivity low/high (V)')
    print(NOM, LOW, HIGH, divider(.784, -.0035), divider(.816, .0035))
    print('POR falling/rising (V), raw release margin (mV)',
          falling, rising, 1000 * (LOW - rising))
    print('Removed R29 circuit rise (ns/V) with two typical inputs only',
          10 * 7 * log((NOM - .8) / (NOM - 2)) / 1.2)
    # Shared U14/U18 open drains. Units are kOhm, mA, pF and volts.
    top, bottom = 24.3 * 1.001, 100 * .999
    parallel = top * bottom / (top + bottom)
    high = parallel * (4.75 / top - .0105)
    print('R42 max pull-up (mA), shared high (V)', 5.25 / (24.3 * .999), high)
    print('High case with input sourcing (V)',
          (5.25 / (24.3 * .999) + .005) / (1 / (24.3 * .999) + 1 / 100.1))
    for pf in (20, 50, 100):
        print('Shared pF, time to 2.74 V (us)', pf,
              parallel * pf / 1000 * log(high / (high - 2.74)))
    for pg in (False, True):
        for reset in (False, True):
            for shutdown_ok in (False, True):
                shared = not ((not pg) or (not reset))
                assert (shared and shared) == (pg and reset)
                assert (shared and shutdown_ok) == (pg and reset and shutdown_ok)
    for vin in (6, 7.2, 8.4):
        duty = NOM / vin
        ripple = NOM * (1 - duty) / (2.64 * .75)
        rms = sqrt(2.5 ** 2 + ripple ** 2 / 12)
        print('VIN, ripple, peak, valley, RMS (A), IC conduction (W), EPS (A)',
              vin, ripple, 2.5 + ripple / 2, 2.5 - ripple / 2, rms,
              rms ** 2 * (.045 + .030 * duty),
              (5 * 2.64 + NOM * 2.5) / (.85 * vin))
    for step in (.5, .9, 1, 1.9):
        print('Step (A), Eq. 12 effective uF at 6 V for 50 mV',
              step, 3.96 * step ** 2 / (.05 * min(NOM, 6 - NOM)))
    print('Far pair voltage at U6 resistance 8.7/12/15 mOhm (V)')
    for i in [(1, 0, 0), (1, .6, 0), (1, .6, .9)]:
        print(i, [round(socket(*i, r), 4) for r in (8.7, 12, 15)])
    print('Nominal 2.5 A example (V)', socket(
        1, .6, .9, 8.7, 3.9, 15 / (18 * 1.2358), NOM))
    # Full 0.08 mm mesh result, independent of the sensitivity coefficients.
    print('Before (V), no allowance for input surface copper')
    for u6 in (90, 150, 200):
        print(u6, LOW - (4.6262 - .4795 + 15 + 57.3902 + u6 + 7.4828) / 1000)
    for v in (LOW, divider(.784, -.0035)):
        print('AON input, CAN and camera supply vias (V)', v,
              [v - (AON * 2.5 + 15 + d) / 1000
               for d in [26.7257, 34.4753, 35.078, 33.4785]])
        for u6 in (8.7, 12, 15):
            for branch in (1.4207, FAR, 14.2935):
                mv = AON * 2.5 + 15 + 27.8233 + INPUT + u6 + branch
                j1 = v - mv / 1000
                margin = 1000 * (j1 - FLOOR)
                print('U6, outer loss, J1 (V), margin (mV), after 40 mV',
                      u6, branch, round(j1, 6), round(margin, 2),
                      round(margin - 40, 2))
    print('RC time to 10% (us), carrier, 1.8 V, Wi-Fi with bias sustained')
    print([r * c * log(10) for r, c in [(1.5, 15.3), (10, 2.3), (25, 10)]])


if __name__ == '__main__':
    main()
