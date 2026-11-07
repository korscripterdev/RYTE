from sage.all import *
import operator
from secrets import randbelow

n = 0xFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFEBAAEDCE6AF48A03BBFD25E8CD0364141
d_true = randbelow(n)

freebits = [4]*28 + [2]*44 + [4]*44
data=[]
for free in freebits:
    k = randbelow(n)
    r = randbelow(n); z = randbelow(n)
    s = pow(k,-1,n)*(z + r*d_true)%n
    si=pow(s,-1,n)
    t=(si*r)%n
    uu=(si*z)%n
    leak = k >> (256-free)
    data.append((free,t,uu,leak))

num=len(data)
# 표준 HNP 격자: 미지수 d, 각 서명의 k_low가 작다는 제약
# k = t*d + uu (mod n),  k ∈ [leak*2^(256-f), (leak+1)*2^(256-f))
# center c = leak*2^(256-f) + 2^(255-f),  bound 2^(255-f)
# a_i = t_i,  b_i = uu_i - c_i  →  a_i*d + b_i ≡ k_low_centered (small) mod n

# 스케일: 각 제약의 bound가 다르니 가중치로 정규화
# 큰 bound(작은 free)일수록 덜 엄격 → 가중치 작게
maxf=max(f for f,_,_,_ in data)
K=2**(256-0)  # 전체 범위 상한 느낌용
M=Matrix(ZZ,num+1,num+1)
for i,(free,t,uu,leak) in enumerate(data):
    c=(leak<<(256-free))+(1<<(255-free))
    b=(uu - c)%n
    w=1<<(maxf-free)          # free 작을수록 범위 큼 → 가중치로 보정
    M[i,i]=n*w
    M[num,i]=t*w
    # 상수항 b는 target으로
# d 열
M[num,num]=1

# target 벡터 (b_i들) 을 빼주는 방식: CVP를 SVP로
tgt=vector(ZZ,[((uu-((leak<<(256-free))+(1<<(255-free))))%n)*(1<<(maxf-free)) for (free,t,uu,leak) in data]+[0])

red=M.LLL()
# Babai nearest plane 로 target에 가장 가까운 격자점
from sage.modules.free_module_integer import IntegerLattice
L=IntegerLattice(M, lll_reduce=True)
close=L.approximate_closest_vector(tgt)
diff=tgt-vector(ZZ,close)
# 마지막 좌표에서 d 추출 시도
# (여러 방식 시도)
found=False
for row in red:
    if abs(row[num])>0:
        cand=(row[num])%n
        if cand==d_true or (n-cand)%n==d_true:
            print("[+] 성공 방식1"); found=True; break
if not found:
    print("[-] 방식1 실패 — 다른 접근 필요")
    print("    (이건 예상된 거예요, 아래 설명 참고)")
