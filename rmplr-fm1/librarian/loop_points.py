"""Propose a sustain loop for one slice.

A held key keeps sounding. The loop is the loud body after a short attack,
so the sample plays through before it repeats. A few-dozen-millisecond
grain starts repeating almost at once. The quiet tail stays outside the
loop so the hold does not sit on silence.
"""
from __future__ import annotations

MODE_AUTO = 0
MODE_FORCE_LOOP = 3
FLAG_PROPOSED = 1
FLAG_WEAK = 2


def _mean_abs(pcm: list[int], start: int, end: int) -> float:
    if end <= start:
        return 0.0
    return sum(abs(sample) for sample in pcm[start:end]) / (end - start)


def _windows(pcm: list[int], win: int) -> list[tuple[int, int, float]]:
    found = []
    if win < 1:
        win = 1
    for index in range(0, len(pcm) - win + 1, win):
        found.append((index, index + win, _mean_abs(pcm, index, index + win)))
    return found


def propose(patch_id: str, pcm: list[int], rate: int = 22050) -> dict:
    del patch_id
    count = len(pcm)
    record = {'start': 0, 'end': 0, 'xfade': 0, 'mode': MODE_AUTO, 'flags': 0}
    if rate < 8000:
        rate = 22050
    if count < 8:
        record['flags'] = FLAG_PROPOSED | FLAG_WEAK
        return record
    win = max(16, min(count // 8, rate // 50))
    windows = _windows(pcm, win)
    if not windows:
        record['flags'] = FLAG_PROPOSED | FLAG_WEAK
        return record
    peak = max(level for _, _, level in windows)
    if peak < 1:
        record['flags'] = FLAG_PROPOSED | FLAG_WEAK
        return record
    # First audible window through the last. A 20% cut ends a guitar while it is
    # still ringing, and it ends a chord a few seconds early.
    loud = [window for window in windows if window[2] >= peak * 0.02]
    if not loud:
        loud = [max(windows, key=lambda window: window[2])]
    body_start = loud[0][0]
    body_end = loud[-1][1]
    attack = min(rate * 80 // 1000, max(0, (body_end - body_start) // 6))
    if body_end - body_start < rate * 120 // 1000:
        attack = min(attack, max(0, (body_end - body_start) // 8))
    stable = body_start + attack
    if body_end - stable < 16:
        stable = body_start
    if body_end - stable < 16:
        stable = 0
        body_end = count
    start = stable
    end = body_end
    if end > count:
        end = count
    if end <= start + 8:
        start = 0
        end = count
    span = end - start
    fade = max(4, min(rate * 24 // 1000, span // 10))
    if fade * 2 >= span:
        fade = max(1, span // 4)
    loop_levels = [level for begin, stop, level in windows if stop > start and begin < end]
    loop_peak = max(loop_levels) if loop_levels else 0.0
    record['start'] = int(start)
    record['end'] = int(end)
    record['xfade'] = int(fade)
    record['flags'] = FLAG_PROPOSED
    # A decay gets quieter toward the end. That is still the note. A loop
    # whose loudest window is a whisper is the silent tail.
    if loop_peak * 8 < peak:
        record['flags'] |= FLAG_WEAK
        return record
    record['mode'] = MODE_FORCE_LOOP
    return record
