from sage.all import *
from secrets import randbelow

n = 0xFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFEBAAEDCE6AF48A03BBFD25E8CD0364141
d_true = randbelow(n)
freebits=[4]*28+[2]*44+[4]*44
sigs=[]
for free in freebits:
    k=randbelow(n); r=randbelow(n); z=randbelow(n)
    s=pow(k,-1,n)*(z+r*d_true)%n; si=pow(s,-1,n)
    sigs.append((free,(si*r)%n,(si*z)%n,k>>(256-free)))
m=len(sigs)

# 유리수 격자로 명확하게. QQ 사용.
# 변수: d, e_0..e_{m-1}.  t_i*d - e_i + c_i ≡ 0 (mod n)
# 격자 기저 (m+1 x m+1 형태, 표준 CVP→SVP embedding)
B=2**256
M=Matrix(QQ,m+2,m+2)
for i,(free,t,u,leak) in enumerate(sigs):
    M[i,i]=n
    M[m,i]=t
    c=(leak<<(256-free))+(1<<(255-free))
    M[m+1,i]=(u-c)%n
# d 성분은 ~n 크기, 오차 e_i는 ~2^(255-free). 균형 위해:
# d-행 가중치 = 1 (d는 n보다 작음)
# 상수-행 가중치 = B (embedding)
M[m,m]=QQ(1)/B          # d를 작게
M[m+1,m+1]=1

red=M.LLL()
found=False
for row in red:
    if row[m+1] in (1,-1):
        sign=row[m+1]
        cand=(sign*row[m]*B)%n
        if cand==d_true:
            print("[+] 성공!! d:",hex(cand)[:24]); found=True; break
if not found:
    print("[-] 실패. 상위 행들:")
    for row in red[:5]:
        print("   ", row[m], row[m+1])
    print("   d:",hex(d_true)[:24])
