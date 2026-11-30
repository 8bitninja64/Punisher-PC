from pathlib import Path
import subprocess,sys,hashlib,json
r=Path(__file__).resolve().parents[2];tool=Path(__file__).parent;o=Path(sys.argv[1]);o.mkdir(parents=True,exist_ok=True)
subprocess.run([sys.executable,str(r/'tools/register_span_probe/prepare.py'),str(o)],check=True)
p=o/'executor.c';p.write_text(p.read_text()+'\n'+(tool/'span.inc').read_text())
p=o/'scanner.c';s=p.read_text();s='static int probe_index_enabled=1;\n'+s
a='    while (s_pend_left && s_get < PB_RAM_BYTES && s_get != put) {';assert s.count(a)==1
s=s.replace(a,'''
        if(probe_index_enabled && s_exec_enabled && s_pend_left>=4 && s_get<PB_RAM_BYTES && s_get!=put && s_pend_noninc && !s_pend_subch && (s_pend_method==0x1800 || s_pend_method==0x1808)){
            unsigned available=(PB_RAM_BYTES-s_get)/4;
            if(put>=s_get && (put-s_get)/4<available)available=(put-s_get)/4;
            if(s_pend_left<available)available=s_pend_left;
            extern unsigned probe_index_span(unsigned,unsigned,const uint32_t*,unsigned);
            unsigned done=available>=4?probe_index_span(0,s_pend_method,(const uint32_t*)(mem+(0x80000000u|s_get)),available):0;
            if(done){if(s_scan_enabled)for(unsigned i=0;i<done;++i)note(0,s_pend_method);
                s_get=(s_get+done*4)&PB_PHYS_MASK;s_pend_i+=done;s_pend_left-=done;*words+=done;}
        }
'''+a);s+='\nvoid probe_index_enable(int enabled){probe_index_enabled=enabled;}\n';p.write_text(s)
# Existing walker tests retain their callback-patches-later-command controls.
p=o/'walk.c';s=p.read_text();s+='''
unsigned probe_index_span(unsigned sub,unsigned method,const uint32_t *words,unsigned n){
 if(sub||(method!=0x1800&&method!=0x1808)||n<2)return 0;
 for(unsigned i=0;i<n;++i)nv2a_pb_exec_method(sub,method,words[i]);return n;
}
''';p.write_text(s)
(o/'index_receipt.json').write_text(json.dumps({p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in o.iterdir() if p.is_file() and p.name!='index_receipt.json'},indent=2))
