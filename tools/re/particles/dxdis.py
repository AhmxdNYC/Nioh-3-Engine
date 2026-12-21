import sys,struct,ctypes
d=open(sys.argv[1],'rb').read(); s=int(sys.argv[2],16); sz=struct.unpack_from('<I',d,s+24)[0]
blob=d[s:s+sz]
dc=ctypes.WinDLL('d3dcompiler_47.dll')
out=ctypes.c_void_p()
hr=dc.D3DDisassemble(ctypes.c_char_p(blob),ctypes.c_size_t(sz),0,None,ctypes.byref(out))
assert hr==0,hex(hr&0xffffffff)
class Blob: pass
vt=ctypes.cast(ctypes.cast(out,ctypes.POINTER(ctypes.c_void_p))[0],ctypes.POINTER(ctypes.c_void_p))
GetPtr=ctypes.WINFUNCTYPE(ctypes.c_void_p,ctypes.c_void_p)(vt[3]); GetSize=ctypes.WINFUNCTYPE(ctypes.c_size_t,ctypes.c_void_p)(vt[4])
p=GetPtr(out); n=GetSize(out)
sys.stdout.write(ctypes.string_at(p,n).decode('latin1'))
