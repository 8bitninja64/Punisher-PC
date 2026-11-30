"""Compare retained 48 kHz stereo outputs without launching either title.

Reports energy-envelope alignment and sample statistics, not bit equivalence.
Reference may include Windows processing/gain and emulator boot audio.
"""
import argparse
import hashlib
import json
from pathlib import Path
import wave
import numpy as np
BLOCK_FRAMES=48
BLOCK_SECONDS=BLOCK_FRAMES/48000


def load(path):
    with wave.open(str(path),'rb') as source:
        if (source.getnchannels(),source.getsampwidth(),source.getframerate())!=(2,2,48000):
            raise ValueError('Require 48 kHz stereo signed 16-bit PCM')
        return np.frombuffer(source.readframes(source.getnframes()),dtype='<i2').reshape(-1,2).astype(np.float64)


def stats(pcm):
    return dict(frames=len(pcm),mean=float(pcm.mean()),rms=float(np.sqrt(np.mean(pcm*pcm))),
                peak=float(np.max(np.abs(pcm))),rails=int(np.count_nonzero((pcm==-32768)|(pcm==32767))))


def envelope(pcm):
    blocks=pcm[:len(pcm)//BLOCK_FRAMES*BLOCK_FRAMES].reshape(-1,BLOCK_FRAMES,2)
    return np.sqrt(np.mean(blocks*blocks,axis=(1,2)))


def match(reference,query):
    if len(reference)<len(query) or len(query)<2: raise ValueError('Insufficient alignment samples')
    centered=query-query.mean()
    query_energy=float(centered@centered)
    if query_energy==0: return None
    sums=np.concatenate(([0.0],np.cumsum(reference)))
    squares=np.concatenate(([0.0],np.cumsum(reference*reference)))
    rolling_sum=sums[len(query):]-sums[:-len(query)]
    rolling_squared=squares[len(query):]-squares[:-len(query)]
    energy=np.maximum(rolling_squared-rolling_sum*rolling_sum/len(query),0)
    size=1<<(len(reference)+len(query)-2).bit_length()
    product=np.fft.rfft(reference,size)*np.fft.rfft(centered[::-1],size)
    numerator=np.fft.irfft(product,size)[len(query)-1:len(reference)]
    correlation=numerator/np.sqrt(np.maximum(energy*query_energy,1e-20))
    correlation[energy<1e-8]=-1
    index=int(np.argmax(correlation))
    return dict(reference_start_seconds=index*BLOCK_SECONDS,correlation=float(correlation[index]))


def waveform_match(reference,query,expected):
    """Refine an established envelope offset by +/- one millisecond."""
    b=query[:,0]-query[:,0].mean()
    power=float(b@b)
    if not power: return None
    best=None
    for delta in range(-48,49):
        start=expected+delta
        if start<0 or start+len(query)>len(reference): continue
        candidate=reference[start:start+len(query)]
        a=candidate[:,0]-candidate[:,0].mean()
        variance=float(a@a)
        if not variance: continue
        corr=float(np.sum(a*b)/np.sqrt(variance*power))
        if best is None or corr>best[0]: best=(corr,start)
    if best is None: return None
    corr,start=best; aligned=reference[start:start+len(query)]
    gain=float(np.sum(aligned*query)/np.sum(query*query))
    return dict(reference_start_seconds=start/48000,left_correlation=corr,
                least_squares_gain=gain,residual_rms=float(np.sqrt(np.mean((aligned-query*gain)**2))))


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('reference',type=Path); ap.add_argument('native',type=Path)
    ap.add_argument('--output',type=Path,required=True)
    ap.add_argument('--waveform',action='store_true',help='Refine aligned windows at sample precision')
    args=ap.parse_args()
    if args.output.exists(): raise ValueError('Preserve earlier reports')
    ref,native=load(args.reference),load(args.native)
    r,n=envelope(ref),envelope(native)
    anchor=match(r,n[:min(len(n),round(19/BLOCK_SECONDS))])
    report=dict(reference=str(args.reference),native=str(args.native),anchor=anchor,envelope_block_frames=BLOCK_FRAMES,
                reference_sha256=hashlib.sha256(args.reference.read_bytes()).hexdigest(),
                native_sha256=hashlib.sha256(args.native.read_bytes()).hexdigest(),
                reference_stats=stats(ref),native_stats=stats(native),windows=[],
                note='Envelope matches are diagnostic only; host gain, resampling and clock drift prevent bit-exact claims.')
    for start,end in ((0,5),(5,10),(10,15),(15,19),(19,20)):
        if end*48000>len(native): continue
        # Anchor the sequence before refining each window by at most 50 ms.
        # A loud one-second ending alone can correlate with an unrelated intro.
        if not anchor: continue
        expected=anchor['reference_start_seconds']+start
        first=max(0,round((expected-.05)/BLOCK_SECONDS))
        last=min(len(r),round((expected+end-start+.05)/BLOCK_SECONDS))
        matched=match(r[first:last],n[round(start/BLOCK_SECONDS):round(end/BLOCK_SECONDS)])
        if matched: matched['reference_start_seconds']+=first*BLOCK_SECONDS
        row=dict(native_start_seconds=start,native_end_seconds=end,native_stats=stats(native[start*48000:end*48000]),match=matched)
        if matched:
            offset=round(matched['reference_start_seconds']*48000)
            row['reference_stats']=stats(ref[offset:offset+(end-start)*48000])
            if args.waveform:
                row['waveform']=waveform_match(ref,native[start*48000:end*48000],offset)
        report['windows'].append(row)
    args.output.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))


if __name__=='__main__': main()
