from sage.all import *
from secrets import randbelow

n = 0xFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFEBAAEDCE6AF48A03BBFD25E8CD0364141

def attack(sigs):
    # sigs: list of (free, t, u, leak)  where k = t*d+u (mod n), top `free` bits = leak
    m=len(sigs)
    # 오차 e_i = k_i - (leak_i<<(256-f) + 2^(255-f)),  |e_i| < 2^(255-f)
    # 작은 쪽 bound 를 기준으로 가중치 정수화
    minbound=min(256-f for f,_,_,_ in sigs)   # 가장 작은 (256-free) = 가장 타이트
    # 각 서명 bound = 2^(256-f-1). 공통 스케일로 2^(minbound) 사용.
    scale=2**(256- max(f for f,_,_,_ in sigs))  # 안전하게 가장 큰 범위 기준
    # 표준 정수 embedding (m+1)x(m+1):
    # [ n            ]
    # [   n          ]
    # [     ...      ]
    # [ t0 t1 .. B/.. ]   <- d row
    # 상수항은 target
    B=Matrix(ZZ,m+1,m+1)
    for i in range(m): B[i,i]=n
    for i,(f,t,u,leak) in enumerate(sigs):
        B[m,i]=t
    B[m,m]=1   # d tracker (가중치는 아래 target과 함께)
    # target = c_i - u_i  (우리가 빼고 싶은 상수)
    tgt=[]
    for (f,t,u,leak) in sigs:
        c=(leak<<(256-f))+(1<<(255-f))
        tgt.append((c-u)%n)
    tgt.append(0)
    tgt=vector(ZZ,tgt)
    # Babai CVP
    from sage.modules.free_module_integer import IntegerLattice
    L=IntegerLattice(B)
    cv=L.babai(tgt)      # 가장 가까운 격자점
    # 격자점 = (t_i*d mod n 보정, ..., d). 마지막 좌표가 d
    dcand=cv[m]%n
    return dcand

# ---- 자가검증 ----
d_true=randbelow(n)
freebits=[4]*28+[2]*44+[4]*44
sigs=[]
for free in freebits:
    k=randbelow(n); r=randbelow(n); z=randbelow(n)
    s=pow(k,-1,n)*(z+r*d_true)%n; si=pow(s,-1,n)
    sigs.append((free,(si*r)%n,(si*z)%n,k>>(256-free)))

got=attack(sigs)
print("복원:",hex(got)[:24])
print("진짜:",hex(d_true)[:24])
print("일치!" if got==d_true else "불일치 (음수형?: %s)"%("예" if (n-got)%n==d_true else "아니오"))
