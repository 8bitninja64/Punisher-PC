from pathlib import Path
import sys,json,hashlib,difflib
root=Path(__file__).resolve().parents[2]
out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
s=(root/'external/xboxrecomp/src/kernel/nv2a_pb_exec.c').read_text()
old='        case 0:  bytes = 4;                        break;  /* D3DCOLOR   */'
new='''        case 1: case 5: bytes = 2 * s_gpu.attr[a].size; break; /* shorts */
        case 6: bytes = 4; break; /* packed normal */
'''+old
assert s.count(old)==1
candidate=s.replace(old,new)
aligned=candidate
start=aligned.index('    for (a = 0; a < NV_VERTEX_ATTRS; a++) {',aligned.index('static void draw_inline_array(void)'))
end=aligned.index('    vsize = off;',start)
aligned=aligned[:start]+"""    for (a = 0; a < NV_VERTEX_ATTRS; a++) {
        uint32_t align;
        if (!s_gpu.attr[a].size) continue;
        switch (s_gpu.attr[a].type) {
        case 1: case 5: align=2; break;
        case 4: align=1; break;
        default: align=4; break;
        }
        off=(off+align-1)&~(align-1);
        s_gpu.attr[a].offset=off;
        off+=attr_elem_bytes(&s_gpu.attr[a]);
    }
"""+aligned[end:]
assert aligned.count('if (at + 4 > (size_t)s_gpu.inline_count * 4)')==1
aligned=aligned.replace('if (at + 4 > (size_t)s_gpu.inline_count * 4)',
                        'if (at + attr_elem_bytes(a) > (size_t)s_gpu.inline_count * 4)')
old_transform='return s_gpu.composite_set && (s_gpu.xf_mode & 3) != 2\n        && !s_gpu.inline_active;'
assert aligned.count(old_transform)==1
transformed=aligned.replace(old_transform,'return s_gpu.composite_set && (s_gpu.xf_mode & 3) != 2;')
for name,text in [('baseline',s),('candidate',candidate),('aligned',aligned),('transformed',transformed)]:
 start=text.index('static void draw_inline_array(void)')
 end=text.index('/* Draw the vertices SET_VERTEX3F/4F',start)
 part=text[start:end]
 # Capture decoded values immediately before actual primitive dispatch; no GPU behavior changed.
 hook='''    s_gpu.inline_active = 1;
    { extern void probe_value(unsigned,unsigned,unsigned,int,int,const float *,const float *);
      for(unsigned vi=0;vi<count;++vi)for(unsigned ai=0;ai<NV_VERTEX_ATTRS;++ai)if(saved[ai].size){
        float x[4],y[4];int ix=fetch_attr(&s_gpu.attr[ai],vi,x);
        s_gpu.inline_active=0;int iy=fetch_attr(&saved[ai],vi,y);s_gpu.inline_active=1;
        probe_value(count,vi,ai,ix,iy,x,y);
      }
    }
'''
 assert part.count('    s_gpu.inline_active = 1;\n')==1
 text=text[:start]+part.replace('    s_gpu.inline_active = 1;\n',hook)+text[end:]
 (out/(name+'.c')).write_text(text)
for name,changed in [('candidate',candidate),('aligned',aligned),('transformed',transformed)]:
 (out/(name+'.patch')).write_text(''.join(difflib.unified_diff(s.splitlines(True),changed.splitlines(True),fromfile='a/src/kernel/nv2a_pb_exec.c',tofile='b/src/kernel/nv2a_pb_exec.c')))

receipt={n:hashlib.sha256(t.encode()).hexdigest() for n,t in [('baseline',s),('candidate',candidate),('aligned',aligned),('transformed',transformed)]}
receipt['generated']={n:hashlib.sha256((out/(n+'.c')).read_bytes()).hexdigest() for n in ('baseline','candidate','aligned','transformed')}
(out/'LICENSE.xboxrecomp').write_bytes((root/'external/xboxrecomp/LICENSE').read_bytes())
(out/'receipt.json').write_text(json.dumps(receipt,indent=2))
