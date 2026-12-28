#pragma once
#include <windows.h>
#include <xinput.h>
#include <cstdlib>
struct ModMenuPadActions {
 struct Result{int horizontal=0,vertical=0,scroll=0;bool activate=false,close=false;};
 WORD previous=0;int direction=0;DWORD repeatAt=0,scrollAt=0;
 void Arm(const XINPUT_GAMEPAD& pad){previous=pad.wButtons;direction=0;repeatAt=scrollAt=0;}
 Result Update(const XINPUT_GAMEPAD& pad,DWORD now){
  Result action;WORD pressed=WORD(pad.wButtons&~previous);previous=pad.wButtons;
  action.activate=(pressed&XINPUT_GAMEPAD_A)!=0;
  action.close=(pressed&(XINPUT_GAMEPAD_B|XINPUT_GAMEPAD_START))!=0;
  int next=0;
  if((pad.wButtons&(XINPUT_GAMEPAD_DPAD_LEFT|XINPUT_GAMEPAD_LEFT_SHOULDER))||pad.sThumbLX<-16000)next=-1;
  else if((pad.wButtons&(XINPUT_GAMEPAD_DPAD_RIGHT|XINPUT_GAMEPAD_RIGHT_SHOULDER))||pad.sThumbLX>16000)next=1;
  else if((pad.wButtons&XINPUT_GAMEPAD_DPAD_UP)||pad.sThumbLY>16000)next=-2;
  else if((pad.wButtons&XINPUT_GAMEPAD_DPAD_DOWN)||pad.sThumbLY<-16000)next=2;
  bool changed=next!=direction;
  if(next&&(changed||LONG(now-repeatAt)>=0)){if(next==-1||next==1)action.horizontal=next;else action.vertical=next/2;repeatAt=now+(changed?400:120);}
  direction=next;
  if(abs(int(pad.sThumbRY))>16000&&(!scrollAt||LONG(now-scrollAt)>=0)){action.scroll=pad.sThumbRY>0?-3:3;scrollAt=now+100;}
  return action;
 }
};
