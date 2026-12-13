"""
Cuts the fight-music loops from the user's ElevenLabs tracks (2026-12-13) into Tools/Audio/source/MUS_Combat_*.wav.
For each track it takes the most intense ~45 s stretch (highest loudness + rhythmic onset density, before the
outro), snaps it to whole bars at the track's tempo, and crossfades the end into the start so it loops seamlessly.
Needs: pip install numpy miniaudio. miniaudio cannot open non-ASCII paths, so copy the sources first to ASCII
names: boss.mp3, quarry.mp3, river.mp3, forest.mp3.
Run: python cut_combat_music.py <dir with the 4 mp3s> <output dir>
Then import with Tools/Python/import_sounds.py.
"""
import sys, os, wave
import numpy as np, miniaudio

SR = 44100
def load(p):
    d=miniaudio.decode_file(p, output_format=miniaudio.SampleFormat.FLOAT32, nchannels=2, sample_rate=SR)
    return np.frombuffer(d.samples, dtype=np.float32).reshape(-1,2)
def onset_env(mono, hop=512, n=2048):
    win=np.hanning(n); frames=1+(len(mono)-n)//hop
    idx=np.arange(n)[None,:]+hop*np.arange(frames)[:,None]
    spec=np.abs(np.fft.rfft(mono[idx]*win,axis=1))
    logs=np.log1p(100*spec)
    flux=np.maximum(0,np.diff(logs,axis=0)).sum(1)
    rms=np.sqrt((mono[idx]**2).mean(1))
    return np.concatenate([[0],flux]), rms, hop/SR

# name, file, bpm, approx start, bars, end of full-energy content (before outro/fade)
JOBS=[("MUS_Combat_Boss","boss.mp3",143.6,78.9,27,123.0),
      ("MUS_Combat_Quarry","quarry.mp3",136.0,100.8,25,144.0),
      ("MUS_Combat_River","river.mp3",120.2,74.9,22,118.5),
      ("MUS_Combat_Forest","forest.mp3",105.5,42.9,20,118.0)]
XF=0.35  # loop crossfade seconds
src, out = sys.argv[1], sys.argv[2]
for name,f,bpm,st,bars,cend in JOBS:
    x=load(os.path.join(src, f)); mono=x.mean(1); dur=len(x)/SR
    env,rms,dt=onset_env(mono); fps=1/dt
    beat=60/bpm; L=bars*4*beat
    st=min(st, cend-L-XF-4*beat)
    # beat phase: comb-sum onset env over the window for candidate offsets within one bar
    best=None
    for off in np.arange(0,4*beat,dt):
        ts=st+off+np.arange(bars*4)*beat
        idx=(ts*fps).astype(int); v=env[idx].sum()+0.5*env[idx[::4]].sum()
        if best is None or v>best[0]: best=(v,off)
    s0=st+best[1]-0.02
    a=int(s0*SR); n=int(L*SR); xf=int(XF*SR)
    seg=x[a:a+n].copy(); tail=x[a+n:a+n+xf]
    r=np.linspace(0,1,xf)[:,None]
    seg[:xf]=seg[:xf]*np.sqrt(r)+tail*np.sqrt(1-r)   # tail flows into head -> seamless loop
    peak=np.abs(seg).max(); seg*=min(1.0,0.95/peak)
    pcm=(np.clip(seg,-1,1)*32767).astype(np.int16)
    with wave.open(os.path.join(out,name+".wav"),"wb") as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR); w.writeframes(pcm.tobytes())
    er=rms[int(s0*fps):int((s0+L)*fps)].mean()
    print("%s: %s  %.2fs -> %.2fs (%.2fs, %d bars @ %.1f BPM) rms=%.3f vs track %.3f"%(name,f,s0,s0+L,L,bars,bpm,er,rms.mean()))
