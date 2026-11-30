"""Prepare an isolated new-frame-driven presenter, retaining the GDI reference."""
from pathlib import Path
import sys,json,hashlib,difflib,shutil
r=Path(__file__).resolve().parents[2];out=Path(sys.argv[1]).resolve()
assert out.is_relative_to(r/'private/test_evidence');out.mkdir(exist_ok=False)
source=r/'external/xboxrecomp/src/video/fb_present.c';original=source.read_text();s=original
def replace(a,b):
 global s
 assert s.count(a)==1,a
 s=s.replace(a,b)
replace('static LONG          s_present_idx = -1;', 'static HANDLE s_frame_ready; /* protected by s_present_lock, including close */\nstatic unsigned long long s_present_serial;\nstatic LONG          s_present_idx = -1;')
replace('static void fb_overlay(void)','static int fb_overlay(void)')
replace('    bool presented = false;','    bool presented = false;\n    int changed = 0;')
replace('    if (!s_rgb || !nv2a_hook_pvideo_snapshot(regs)) return;','    if (!s_rgb || !nv2a_hook_pvideo_snapshot(regs)) return 0;')
replace('        free(s_pvideo_source);\n        s_pvideo_source = NULL;\n        if (regs[NV_PVIDEO_STOP / 4] & 1u) return;', '        changed = s_pvideo_source != NULL;\n        free(s_pvideo_source);\n        s_pvideo_source = NULL;\n        if (regs[NV_PVIDEO_STOP / 4] & 1u) return changed;')
replace('        presented = true;','        presented = true;\n        changed = 1;')
replace('                       s_fb_width, s_fb_height, s_pvideo_bank);\n}', '                       s_fb_width, s_fb_height, s_pvideo_bank);\n    return changed;\n}')
replace('    s_present_idx = next;', '    s_present_idx = next;\n    ++s_present_serial;\n    if (s_frame_ready && !SetEvent(s_frame_ready)) {\n        fprintf(stderr,"[PRESENT ERROR] frame event signal failed (%lu)\\n",GetLastError());\n        ExitProcess(96);\n    }')
replace('static int fb_copy_presented_frame(uint32_t *dst)','static int fb_copy_presented_frame(uint32_t *dst, unsigned long long *serial)')
replace('        copied = 1;', '        copied = 1;\n        *serial = s_present_serial;')
replace('    int fb_pinned;', '    int fb_pinned;\n    int on_change = 0, repaint = 1;\n    unsigned long long displayed_serial = 0;')
anchor='    while (InterlockedCompareExchange(&s_fb_running, 1, 1)) {'
replace(anchor,'''    {
        const char *mode = getenv("RECOMP_PRESENT_ON_CHANGE");
        if (mode && !strcmp(mode,"1") && gpu_present_active() && !fb_pinned) {
            AcquireSRWLockExclusive(&s_present_lock);
            s_frame_ready = CreateEventW(NULL,FALSE,FALSE,NULL);
            on_change = s_frame_ready != NULL;
            ReleaseSRWLockExclusive(&s_present_lock);
            if (!on_change) fprintf(stderr,"[PRESENT] event creation failed (%lu); periodic reference retained\\n",GetLastError());
            else fprintf(stderr,"[PRESENT] new-frame notifications enabled; overlay/repaint polling retained\\n");
        }
    }
'''+anchor)
replace('        int paced = 0;', '        int paced = 0, shown = 0;\n        unsigned long long serial = 0;')
replace('            TranslateMessage(&msg);', '            if (msg.message == WM_PAINT || msg.message == WM_SIZE || msg.message == WM_DISPLAYCHANGE) repaint = 1;\n            TranslateMessage(&msg);')
replace('        if (s_rgb && fb_copy_presented_frame(s_rgb)) {','        if (s_rgb && fb_copy_presented_frame(s_rgb, &serial)) {')
replace('''            if (!fb_pinned)
                fb_overlay();
            paced = fb_show(hwnd, hdc, &bi);
        } else if''','''            int overlay_changed = !fb_pinned ? fb_overlay() : 0;
            if (!on_change || serial != displayed_serial || overlay_changed || repaint) {
                paced = fb_show(hwnd, hdc, &bi); shown = 1;
                displayed_serial = serial; repaint = 0;
            }
        } else if''')
replace('''            paced = fb_show(hwnd, hdc, &bi);
        }
        {''','''            paced = fb_show(hwnd, hdc, &bi); shown = 1; repaint = 0;
        }
        {''')
replace('''        if (!paced)
            Sleep(16);                  /* D3D11's Present waited for vsync */''','''        if (on_change) {
            /* New frames wake immediately. The timeout preserves PVIDEO-only
             * updates; window messages wake independently for input/repaint.
             * No guest fence, flip or completion timing is changed here. */
            DWORD count = shown && !paced ? 0 : 1;
            DWORD result = MsgWaitForMultipleObjectsEx(count,count ? &s_frame_ready : NULL,
                16,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
            if (result == WAIT_FAILED) {
                fprintf(stderr,"[PRESENT ERROR] wait failed (%lu)\\n",GetLastError());
                ExitProcess(96);
            }
        } else if (!paced)
            Sleep(16);                  /* D3D11's Present waited for vsync */''')
replace('    gpu_present_shutdown();', '''    AcquireSRWLockExclusive(&s_present_lock);
    if (s_frame_ready) { CloseHandle(s_frame_ready); s_frame_ready = NULL; }
    ReleaseSRWLockExclusive(&s_present_lock);
    gpu_present_shutdown();''')
(out/'presenter.original').write_bytes(source.read_bytes());(out/'presenter.candidate').write_text(s)
(out/'presenter.patch').write_bytes(''.join(difflib.unified_diff(original.splitlines(True),s.splitlines(True),fromfile='a/src/video/fb_present.c',tofile='b/src/video/fb_present.c')).encode())
old=r/'private/test_evidence/controller_sdl_01'
m=json.loads((old/'manifest.json').read_text());m['sources']['external/xboxrecomp/src/video/fb_present.c']=hashlib.sha256(source.read_bytes()).hexdigest()
m['scope']='Raw/controller working build plus optional new-frame-driven D3D11 presenter; guest completion and rendering unchanged.'
for kind in ['renderer','executor','backend_header']:
 for suffix in ['original','candidate']:shutil.copy2(old/(kind+'.'+suffix),out/(kind+'.'+suffix))
(out/'manifest.json').write_text(json.dumps(m,indent=2))
print(out)
