import sys,capstone
IMG='/mnt/user-data/uploads/Nioh3/Nioh3_v6B1FC343_image.bin'
import mmap
f=open(IMG,'rb'); M=mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ)
cs=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_64); cs.detail=False
def dis(a,n=40,old=False):
    for i in cs.disasm(M[a:a+n*8],a):
        print('  %x %-6s %s'%(i.address,i.mnemonic,i.op_str)); n-=1
        if n<=0: break
if __name__=='__main__':
    dis(int(sys.argv[1],16),int(sys.argv[2]) if len(sys.argv)>2 else 30)
