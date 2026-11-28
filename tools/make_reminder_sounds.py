"""生成待办提醒候选提示音（24kHz 16bit 单声道 WAV），供用户试听选择。"""
import math
import os
import struct
import wave

RATE = 24000
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "sounds")
os.makedirs(OUT, exist_ok=True)


def note(freq, duration, decay=6.0, harmonics=((1, 1.0), (2, 0.35), (3, 0.12), (4, 0.05))):
    """带泛音和指数衰减的音符，马林巴/钟声质感。"""
    samples = []
    n = int(RATE * duration)
    for i in range(n):
        t = i / RATE
        env = math.exp(-decay * t / duration) * min(1.0, t * 200)  # 5ms 起音防爆音
        value = sum(amp * math.sin(2 * math.pi * freq * h * t) for h, amp in harmonics)
        samples.append(value * env)
    return samples


def silence(duration):
    return [0.0] * int(RATE * duration)


def save(name, samples, peak=0.75):
    max_amp = max(abs(s) for s in samples) or 1.0
    gain = peak / max_amp
    path = os.path.join(OUT, name)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b"".join(struct.pack("<h", int(s * gain * 32767)) for s in samples))
    print(f"{name}: {len(samples) / RATE:.2f}s")


# A. 清脆叮咚：E6 -> C6 两音下行，干净明亮
save("A_dingdong.wav",
     note(1318.5, 0.55, decay=5.0) + note(1046.5, 0.85, decay=4.5))

# B. 上扬音阶：C5 E5 G5 C6 琶音，积极提示感
save("B_arpeggio.wav",
     note(523.25, 0.32, decay=7.0) + note(659.25, 0.32, decay=7.0) +
     note(783.99, 0.32, decay=7.0) + note(1046.5, 0.75, decay=5.0))

# C. 柔和钟声：A5 单音，泛音丰富，余韵 1.8s
save("C_bell.wav",
     note(880.0, 1.8, decay=3.2,
          harmonics=((1, 1.0), (2, 0.5), (3, 0.25), (4.2, 0.12), (5.4, 0.06))))

# D. 短促双音：D6 A6 快上挑，1s 内干脆利落
save("D_blip.wav",
     note(1174.7, 0.28, decay=9.0) + silence(0.04) + note(1760.0, 0.55, decay=6.5))