#include <windows.h>
static DWORD fake_tick=1000;
static DWORD WINAPI test_tick(void){return fake_tick;}
#define GetTickCount test_tick
#include "usb_gamepad.c"
#undef GetTickCount
DWORD xbox_InputGetState(DWORD port,XBOX_INPUT_STATE *state){(void)port;(void)state;return ERROR_DEVICE_NOT_CONNECTED;}
int xbox_FramebufferKeyDown(int key){(void)key;return 0;}
static int failures;
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d %s\n",__LINE__,#x);failures++;}}while(0)
static int axis(const uint8_t *r,int n){int16_t v;memcpy(&v,r+12+n*2,2);return v;}
int main(void){
 uint8_t r[20];s_script_len=0;
 pad_script_parse("0:lup:500:25,0:p2-rleft:500:50,0:a:500");CHECK(s_script_len==3);
 CHECK(usb_gamepad_report(0,r,20)==20);CHECK(axis(r,1)==8191 && axis(r,0)==0 && r[4]==255);
 CHECK(usb_gamepad_report(1,r,20)==20);CHECK(axis(r,2)==-16383 && axis(r,1)==0 && r[4]==0);
 fake_tick=1600;usb_gamepad_report(0,r,20);CHECK(axis(r,1)==0 && r[4]==0);
 s_script_len=0;pad_script_parse("600:lup:500:0");memset(r,0,sizeof r);r[14]=123;pad_script_apply(0,r);CHECK(axis(r,1)==0);
 s_script_len=0;pad_script_parse("600:ldown+rright:500:100");memset(r,0,sizeof r);pad_script_apply(0,r);CHECK(axis(r,1)==-32767 && axis(r,2)==32767);
 s_script_len=0;pad_script_parse("600:lup:500:101,600:lup:500:-1,600:lup:500:bad,600:lup:500:25x");CHECK(s_script_len==0);
 pad_script_parse("600:lup:500");memset(r,0,sizeof r);pad_script_apply(0,r);CHECK(axis(r,1)==32767);
 printf("scripted analog checks: %d failures\n",failures);return failures?1:0;
}
