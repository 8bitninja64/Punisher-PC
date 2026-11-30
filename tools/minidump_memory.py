"""Read retained Windows x64 full-memory dumps without loading them into RAM.

Layouts follow Windows SDK minidumpapiset.h and the AMD64 CONTEXT in winnt.h.
This is read-only and does not run or attach to the failed executable.
"""
import bisect
import mmap
import struct
from pathlib import Path


class Dump:
    def __init__(self,path):
        self.file=Path(path).open('rb')
        self.data=mmap.mmap(self.file.fileno(),0,access=mmap.ACCESS_READ)
        if self.data[:4]!=b'MDMP': raise ValueError('Not a Windows minidump')
        count,directory=self.unpack('<II',8)
        self.streams={}
        for i in range(count):
            kind,size,offset=self.unpack('<III',directory+12*i)
            self.slice(offset,size); self.streams[kind]=(size,offset)
        _,offset=self.streams[9]
        count,base=self.unpack('<QQ',offset); self.ranges=[]
        for i in range(count):
            address,length=self.unpack('<QQ',offset+16+16*i)
            if base+length>len(self.data): raise ValueError('Truncated memory range')
            self.ranges.append((address,address+length,base));base+=length
        self.ranges.sort();self.starts=[r[0] for r in self.ranges]

    def slice(self,offset,size):
        if offset<0 or size<0 or offset+size>len(self.data): raise ValueError('Truncated dump data')
        return self.data[offset:offset+size]

    def unpack(self,fmt,offset):return struct.unpack(fmt,self.slice(offset,struct.calcsize(fmt)))

    def read(self,address,size):
        pieces=[]
        while size:
            index=bisect.bisect_right(self.starts,address)-1
            if index<0: raise ValueError(f'Uncaptured address {address:x}')
            start,end,offset=self.ranges[index]
            if not start<=address<end: raise ValueError(f'Uncaptured address {address:x}')
            count=min(size,end-address);pieces.append(self.slice(offset+address-start,count))
            size-=count;address+=count
        return b''.join(pieces)

    def u32(self,address):return struct.unpack('<I',self.read(address,4))[0]
    def u64(self,address):return struct.unpack('<Q',self.read(address,8))[0]
    def words(self,address,count):return struct.unpack('<'+'I'*count,self.read(address,count*4))

    def exception(self):
        _,offset=self.streams[6]
        thread=self.unpack('<I',offset)[0]
        size,context=self.unpack('<II',offset+160)
        if size<256:raise ValueError('Incomplete AMD64 context')
        names=('rax','rcx','rdx','rbx','rsp','rbp','rsi','rdi','r8','r9','r10','r11','r12','r13','r14','r15','rip')
        return thread,dict(zip(names,self.unpack('<17Q',context+120)))

    def modules(self):
        _,offset=self.streams[4];count=self.unpack('<I',offset)[0];modules=[]
        for i in range(count):
            base,size,checksum,timestamp,name=self.unpack('<Q4I',offset+4+i*108)
            length=self.unpack('<I',name)[0]
            modules.append(dict(base=base,size=size,name=self.slice(name+4,length).decode('utf-16-le')))
        return modules

    def close(self):self.data.close();self.file.close()
    def __enter__(self):return self
    def __exit__(self,*args):self.close()
