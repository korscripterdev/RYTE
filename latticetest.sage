from sage.all import *
import operator
from secrets import randbelow

n = 0xFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFEBAAEDCE6AF48A03BBFD25E8CD0364141

# 내가 아는 개인키
d_true = randbelow(n)

# 서명 N개 흉내: 각 서명마다 k를 만들고, 그 상위 free비트를 leak으로 공개
N = 116
freebits = [4]*28 + [2]*44 + [4]*44   # 348비트 분포 비슷하게
eqs=[]
ks=[]
for free in freebits:
    k = randbelow(n)
    ks.append((k,free))
    r = randbelow(n)          # 실제론 (k*G).x 지만 테스트엔 랜덤 r로 충분
    z = randbelow(n)
    # ECDSA: s = k^-1 (z + r*d)  →  k = s^-1(z+r*d) ... 역으로 s를 맞춤
    s = pow(k,-1,n)*(z + r*d_true)%n
    si=pow(s,-1,n)
    t=(si*r)%n
    leak = k >> (256-free)    # k의 상위 free비트
    mid_val=(leak<<(256-free))+(1<<(255-free))
    u=(si*z - mid_val)%n
    eqs.append((free,t,u))

num=len(eqs)
M=Matrix(ZZ,num+2,num+2)
Bb=2**256
for i,(free,t,u) in enumerate(eqs):
    sc=1<<(free+1)
    M[i,i]=n*sc
    M[num,i]=t*sc
    M[num+1,i]=u*sc
M[num,num]=1
M[num+1,num+1]=Bb

red=M.LLL()
try: red=red.BKZ(block_size=25)
except: pass

found=False
for row in red:
    if abs(row[num+1])==Bb:
        sign=row[num+1]//Bb
        cand=(row[num]*sign)%n
        if cand==d_true:
            print("[+] 격자 검증 성공! d 복원됨")
            found=True
            break
if not found:
    print("[-] 격자 검증 실패 — 격자 구성이 틀렸음")
    print("    진짜 d:", hex(d_true)[:20],"...")
