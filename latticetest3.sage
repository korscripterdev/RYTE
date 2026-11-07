from sage.all import *
from secrets import randbelow

n = 0xFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFEBAAEDCE6AF48A03BBFD25E8CD0364141
d_true = randbelow(n)

freebits = [4]*28 + [2]*44 + [4]*44
sigs=[]
for free in freebits:
    k=randbelow(n); r=randbelow(n); z=randbelow(n)
    s=pow(k,-1,n)*(z+r*d_true)%n
    si=pow(s,-1,n)
    t=(si*r)%n
    u=(si*z)%n
    leak=k>>(256-free)
    sigs.append((free,t,u,leak))

m=len(sigs)
# 공통 스케일: 가장 작은 bound로 맞춤(정수 격자 유지 위해 분수 대신 곱셈)
# bound_i = 2^(255-free_i). LCM 대신 공통 배수 2^255 사용.
BND=2**255
rows=m+1
Mx=Matrix(ZZ,rows,rows)
for i,(free,t,u,leak) in enumerate(sigs):
    bnd=2**(255-free)
    w=BND//bnd              # 정수 가중치 (free 작을수록 w 작음)
    Mx[i,i]=n*w
    c=(leak<<(256-free))+(1<<(255-free))
    a=t
    b=(u-c)%n
    Mx[m,i]=a*w
    # 상수 b는 마지막에 별도 행 없이, d행에 target로 넣기 위해 아래 구성
# d-열: d를 추적하는 작은 항
Mx[m,m]=1

# target(상수항 b_i*w)을 포함하려면 차원을 하나 더 쓰는게 표준
# 재구성: (m+2)x(m+2)
rows=m+2
M2=Matrix(ZZ,rows,rows)
for i,(free,t,u,leak) in enumerate(sigs):
    bnd=2**(255-free)
    w=BND//bnd
    M2[i,i]=n*w
    c=(leak<<(256-free))+(1<<(255-free))
    M2[m,i]=(t)*w
    M2[m+1,i]=((u-c)%n)*w
M2[m,m]=1
M2[m+1,m+1]=BND

red=M2.LLL()
found=False
for row in red:
    if abs(row[m+1])==BND:
        sign=1 if row[m+1]==BND else -1
        cand=(sign*row[m])%n
        if cand==d_true:
            print("[+] 격자 검증 성공!! d 복원:",hex(cand)[:24],"...")
            found=True; break
if not found:
    print("[-] 아직 실패. red 최단행들의 마지막 두 좌표:")
    for row in red[:4]:
        print("   ...", row[m], row[m+1]==BND, row[m+1]==-BND)
    print("   진짜 d:",hex(d_true)[:24],"...")
