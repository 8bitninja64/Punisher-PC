"""Exercise the actual Windows adapter with SDL virtual pads or a live device."""
import argparse
import ctypes as c
import json
import os
from pathlib import Path
import time

class Pad(c.Structure):
    _fields_ = [('buttons',c.c_uint16),('lt',c.c_uint8),('rt',c.c_uint8),
                ('lx',c.c_int16),('ly',c.c_int16),('rx',c.c_int16),('ry',c.c_int16)]
class State(c.Structure):
    _fields_ = [('packet',c.c_uint32),('pad',Pad)]
class Vibration(c.Structure):
    _fields_ = [('left',c.c_uint16),('right',c.c_uint16)]
class Caps(c.Structure):
    _fields_ = [('type',c.c_uint8),('subtype',c.c_uint8),('flags',c.c_uint16),('pad',Pad),('vibration',Vibration)]

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory',type=Path)
    parser.add_argument('--physical',action='store_true')
    parser.add_argument('--missing-library',action='store_true')
    parser.add_argument('--disabled',action='store_true')
    parser.add_argument('--chain',action='store_true')
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args(); directory=args.directory.resolve()
    os.environ['PUNISHER_SDL_CONTROLLERS']='0' if args.disabled else '1'
    os.environ['PUNISHER_CONTROLLER_DIR']=str(directory/'missing' if args.missing_library else directory)
    if not args.physical:
        for key in ['SDL_JOYSTICK_HIDAPI','SDL_JOYSTICK_RAWINPUT','SDL_JOYSTICK_WGI','SDL_XINPUT_ENABLED','SDL_DIRECTINPUT_ENABLED']:
            os.environ[key]='0'
    for key in list(os.environ):
        if key.startswith('RECOMP_'):del os.environ[key]
    backend=c.CDLL(str(directory/('controller_chain.dll' if args.chain else 'controller_probe.dll')))
    get=backend.punisher_controller_state;get.argtypes=[c.c_uint32,c.POINTER(State)];get.restype=c.c_uint32
    caps=backend.punisher_controller_caps;caps.argtypes=[c.c_uint32,c.c_uint32,c.POINTER(Caps)];caps.restype=c.c_uint32
    rumble=backend.punisher_controller_rumble;rumble.argtypes=[c.c_uint32,c.POINTER(Vibration)];rumble.restype=c.c_uint32
    checks=0
    def check(value):
        nonlocal checks
        assert value
        checks+=1
    def wait(predicate):
        end=time.monotonic()+3
        while time.monotonic()<end:
            if predicate():return
            time.sleep(.01)
        raise AssertionError('Controller state did not converge')
    state=State()
    try:
        check(get(4,c.byref(state))==160);check(get(0,None)==160)
        check(caps(4,0,c.byref(Caps()))==160);check(rumble(0,None)==160)
        if args.missing_library or args.disabled:
            native=c.WinDLL('xinput1_4.dll');native.XInputGetState.argtypes=get.argtypes
            for port in range(4):
                check(get(port,c.byref(state))==native.XInputGetState(port,c.byref(State())))
        elif args.physical:
            end=time.monotonic()+12; connected=set(); samples=[]
            while time.monotonic()<end:
                for port in range(4):
                    if not get(port,c.byref(state)):
                        connected.add(port)
                        value={'port':port,'packet':state.packet,**{name:getattr(state.pad,name) for name,_ in Pad._fields_}}
                        if not samples or value!=samples[-1]:samples.append(value)
                time.sleep(.02)
            check(bool(connected))
            args.output.write_text(json.dumps({'checks':checks,'connected_ports':sorted(connected),'samples':samples,'scope':'Actual adapter physical detection/state samples; user gameplay confirmation separate.'},indent=2)+'\n')
            return
        else:
            s=c.CDLL(str(directory/'SDL2.dll'))
            s.SDL_JoystickOpen.restype=c.c_void_p
            s.SDL_JoystickClose.argtypes=[c.c_void_p]
            s.SDL_JoystickSetVirtualAxis.argtypes=[c.c_void_p,c.c_int,c.c_int16]
            s.SDL_JoystickSetVirtualButton.argtypes=[c.c_void_p,c.c_int,c.c_uint8]
            s.SDL_JoystickSetVirtualHat.argtypes=[c.c_void_p,c.c_int,c.c_uint8]
            check(s.SDL_InitSubSystem(0x2000)==0)
            check(s.SDL_NumJoysticks()==0)
            index=s.SDL_JoystickAttachVirtual(1,6,15,1);check(index>=0)
            joy=s.SDL_JoystickOpen(index);check(bool(joy))
            for axis in [4,5]:check(s.SDL_JoystickSetVirtualAxis(joy,axis,-32768)==0)
            wait(lambda:not get(0,c.byref(state)))
            wait(lambda:not get(0,c.byref(state)) and bytes(state.pad)==bytes(Pad()))
            bits=[0x1000,0x2000,0x4000,0x8000,0x20,0,0x10,0x40,0x80,0x100,0x200,1,2,4,8]
            for button,expected in enumerate(bits):
                check(s.SDL_JoystickSetVirtualButton(joy,button,1)==0)
                wait(lambda:not get(0,c.byref(state)) and state.pad.buttons==expected)
                if args.chain:
                    report=(c.c_ubyte*20)()
                    check(backend.usb_gamepad_report(0,report,20)==20)
                    wire=bytearray(20);wire[1]=20
                    wire[2]=expected & 255
                    for bit,offset in [(0x1000,4),(0x2000,5),(0x4000,6),(0x8000,7),(0x100,8),(0x200,9)]:
                        if expected & bit:wire[offset]=255
                    check(bytes(report)==wire)
                check(s.SDL_JoystickSetVirtualButton(joy,button,0)==0)
                wait(lambda:not get(0,c.byref(state)) and state.pad.buttons==0)
            for axis,name in enumerate(['lx','ly','rx','ry']):
                for value in [-32768,-12345,0,12345,32767]:
                    check(s.SDL_JoystickSetVirtualAxis(joy,axis,value)==0)
                    expected=(32767 if value==-32768 else -value) if axis%2 else value
                    wait(lambda:not get(0,c.byref(state)) and getattr(state.pad,name)==expected)
                s.SDL_JoystickSetVirtualAxis(joy,axis,0)
            for axis,name in [(4,'lt'),(5,'rt')]:
                for value,expected in [(-32768,0),(0,127),(32767,255)]:
                    check(s.SDL_JoystickSetVirtualAxis(joy,axis,value)==0)
                    wait(lambda:not get(0,c.byref(state)) and getattr(state.pad,name)==expected)
                s.SDL_JoystickSetVirtualAxis(joy,axis,-32768)
            wait(lambda:not get(0,c.byref(state)) and bytes(state.pad)==bytes(Pad()))
            packet=state.packet;time.sleep(.04);check(get(0,c.byref(state))==0 and state.packet==packet)
            capability=Caps();check(caps(0,1,c.byref(capability))==0);check(capability.type==1 and capability.subtype==1)
            check(rumble(0,c.byref(Vibration(123,456)))==50) # virtual pad has no rumble callback
            more=[]
            for _ in range(3):more.append(s.SDL_JoystickAttachVirtual(1,6,15,1))
            for port in range(4):wait(lambda port=port:not get(port,c.byref(state)))
            check(s.SDL_JoystickDetachVirtual(index)==0)
            wait(lambda:get(0,c.byref(state))==1167)
            check(bytes(state.pad)==bytes(Pad()))
            for port in range(1,4):check(get(port,c.byref(state))==0)
            s.SDL_JoystickClose(joy)
            replacement=s.SDL_JoystickAttachVirtual(1,6,15,1);check(replacement>=0)
            wait(lambda:not get(0,c.byref(state)))
            backend.punisher_controller_shutdown()
            s.SDL_QuitSubSystem(0x2000)
        args.output.write_text(json.dumps({'checks':checks,'passed':True,'mode':'missing' if args.missing_library else 'disabled' if args.disabled else 'virtual','covers':'Buttons, axis endpoints/zero/inversion, triggers, stable packets, four ports, disconnect/reconnect slot stability, unsupported rumble, invalid parameters, joined shutdown; native fallback in separate modes.'},indent=2)+'\n')
    finally:
        backend.punisher_controller_shutdown()

if __name__=='__main__':main()
