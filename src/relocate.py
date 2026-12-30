# GNU objcopy does not preserve ELF section-symbol associations or PC32 semantics
# when translating ELF objects to COFF. Recover them from the compiler's ELF.
import struct
import sys
from pathlib import Path

elf = Path(sys.argv[1]).read_bytes()
coff_path = Path(sys.argv[2])
coff = bytearray(coff_path.read_bytes())
x86 = elf[4] == 1
assert elf[:6] in (b'\x7fELF\x02\x01', b'\x7fELF\x01\x01')
eh = struct.unpack_from('<16sHHIIIIIHHHHHH' if x86 else '<16sHHIQQQIHHHHHH', elf)
_,_,_,_,_,_,section_offset,_,_,_,_,section_size,count,names_index = eh
sections = [struct.unpack_from('<10I' if x86 else '<IIQQQQIIQQ', elf, section_offset+i*section_size) for i in range(count)]
names_data = sections[names_index]
elf_names = elf[names_data[4]:names_data[4]+names_data[5]]

def str_at(blob, offset):
    return blob[offset:blob.index(0,offset)]

def elf_table(section):
    return elf[section[4]:section[4]+section[5]]

machine,ncoff,_,symbol_offset,symbol_count,opt,_ = struct.unpack_from('<HHIIIHH',coff)
assert machine==(0x14c if x86 else 0x8664) and opt==0
coff_sections={}
str_start=symbol_offset+symbol_count*18
str_table=bytes(coff[str_start:])
for i in range(ncoff):
    name,_,_,size,raw,rel,_,nrel,_,_ = struct.unpack_from('<8sIIIIIIHHI',coff,20+40*i)
    name=name.rstrip(b'\x00')
    if name.startswith(b'/'):
        name=str_at(str_table,int(name[1:]))
    coff_sections[name]=(i+1,size,raw,rel,nrel)

coff_symbols={}
i=0
while i<symbol_count:
    name,_,_,_,storage,aux = struct.unpack_from('<8sIhHBB',coff,symbol_offset+18*i)
    if storage!=103:
        if name[:4]==b'\0'*4:
            name=str_at(str_table,int.from_bytes(name[4:],"little"))
        else:
            name=name.rstrip(b'\0')
        coff_symbols[name]=i
    i+=1+aux

section_symbols={}
additional=bytearray()

def section_ref(index):
    if index not in section_symbols:
        name=str_at(elf_names,sections[index][0])
        number=coff_sections[name][0]
        section_symbols[index]=symbol_count+len(additional)//18
        additional.extend(struct.pack('<8sIhHBB',f'@sec{number:03}'.encode(),0,number,0,3,0))
    return section_symbols[index]

for section in sections:
    _,kind,_,_,offset,size,sym_link,target,_,entry_size=section
    if kind!=(9 if x86 else 4) or not size:
        continue
    name=str_at(elf_names,sections[target][0])
    _,_,raw,rel,nrel=coff_sections[name]
    symtab = sections[sym_link]
    elf_strings=elf_table(sections[symtab[6]])
    target_relocs={}
    for i in range(size//entry_size):
        if x86:
            place,tt=struct.unpack_from('<II',elf,offset+i*entry_size)
            addend=struct.unpack_from('<i',elf,sections[target][4]+place)[0]
            target_relocs[place]=(tt & 255,tt >> 8,addend)
        else:
            place,tt,addend=struct.unpack_from('<QQq',elf,offset+i*entry_size)
            target_relocs[place]=(tt & 0xffffffff,tt >> 32,addend)
    assert len(target_relocs)==nrel, (name,len(target_relocs),nrel)
    for i in range(nrel):
        pos=rel+10*i
        place,_,old=struct.unpack_from('<IIH',coff,pos)
        kind,symbol,addend=target_relocs.pop(place)
        symbol_pos=symtab[4]+symbol*symtab[9]
        if x86:
            sid,st_value,st_size,info,other,st_section=struct.unpack_from('<IIIBBH',elf,symbol_pos)
        else:
            sid,info,other,st_section,st_value,st_size=struct.unpack_from('<IBBHQQ',elf,symbol_pos)
        if info&15==3:
            target_symbol=section_ref(st_section)
        else:
            symbol_name=str_at(elf_strings,sid)
            target_symbol=coff_symbols[symbol_name]
        if kind in (2,4):
            struct.pack_into('<i',coff,raw+place,addend+4)
            target_type=0x14 if x86 else 4
        elif kind==1:
            struct.pack_into('<i' if x86 else '<q',coff,raw+place,addend)
            target_type=(7 if name==b".rsrc" else 6) if x86 else 1
        elif kind in (10,11):
            struct.pack_into('<i',coff,raw+place,addend)
            target_type=3 if name==b".rsrc" else 2
        else:
            raise ValueError((name,place,kind,old))
        struct.pack_into('<IH',coff,pos+4,target_symbol,target_type)
    assert not target_relocs

struct.pack_into('<I',coff,12,symbol_count+len(additional)//18)
coff[str_start:str_start]=additional
coff_path.write_bytes(coff)
