# 44.1 -> 48 kHz filter for the USB input (upd/fw/uac_fir.h): python3 upd/fw/gen_uac_fir.py upd/fw/uac_fir.h
# SPDX-License-Identifier: MPL-2.0
import numpy as np, re, sys
L,M,N,Q=160,147,32,30
T=L*N
n=np.arange(T)-(T-1)/2
fc=20500/(44100*L)          # cycles per sample at the L x rate
h=2*fc*np.sinc(2*fc*n)*np.kaiser(T,8.0)*L
out=[]
for p in range(L//2):
    out.append([int(round(h[p+(N-1-j)*L]*(1<<Q))) for j in range(N)])
txt="/* SPDX-License-Identifier: MPL-2.0\n * 44.1 -> 48 kHz for usb.c's uac_tap48 (upd/fw/gen_uac_fir.py): a Kaiser (beta 8) windowed sinc, 5120 taps,\n * cut at 20500 Hz, as 160 phases of 32 taps (half: the prototype is symmetric), Q30; phase p, tap j (j = 0 the\n * oldest frame of the window) = h[p + (N - 1 - j) * L] */\n#define UAC_FIR_L 160u\n#define UAC_FIR_M 147u\n#define UAC_FIR_N 32u\n#define UAC_FIR_Q 30\nstatic const int32_t UAC_FIR[UAC_FIR_L / 2u][UAC_FIR_N] = {\n"
txt+=",\n".join("    {"+", ".join(map(str,r))+"}" for r in out)+"\n};\n"
open(sys.argv[1],'w').write(txt)



