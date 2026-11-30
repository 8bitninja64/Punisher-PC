"""Read-only diagnostic acknowledgment before ordinary scripted gameplay input.
The caller supplies a reviewed state reader returning paused, frame, unscaled_ms,
and monotonic clock/sleep functions. This does not inject or retry input.
A returned sample window proves observed progress, not future scheduling or hits.
"""
def wait_progress(read,now,sleep,timeout=5):
 start=now();baseline=None;rows=[]
 while now()-start<timeout:
  s=read();rows.append(s)
  if s['paused']:baseline=None
  elif baseline is None:baseline=s
  elif 4<=(s['frame']-baseline['frame'])&0xffffffff<10000 and 100<=(s['unscaled_ms']-baseline['unscaled_ms'])&0xffffffff<10000:return rows
  sleep(.05)
 raise TimeoutError('Unpaused simulation progress not observed')
