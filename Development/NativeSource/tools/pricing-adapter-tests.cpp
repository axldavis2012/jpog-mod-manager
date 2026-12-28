#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include "ticket_pricing_native.h"
static int marker,fee=200,guests=100,maximum=100,changes=0,openState=3;
static float parkSeconds=0;
static void* __stdcall Object(){return &marker;}
static int __fastcall Guests(void*,void*){return guests;}
static int __fastcall Capacity(void*,void*){return maximum;}
static int __fastcall Fee(void*,void*){return fee;}
static int __fastcall Limit(void*,void*){return 5000;}
static int __fastcall Open(void*,void*){return openState;}
static float __fastcall Seconds(void*,void*){return parkSeconds;}
static void __fastcall Change(void*,void*,int delta){fee+=delta;++changes;}
static void Log(const char* message){printf("LOG: %s\n",message);}
static void Check(bool ok,const char* message){printf("%s: %s\n",ok?"PASS":"FAIL",message);if(!ok)exit(1);}
static void Enabled(bool value){WritePrivateProfileStringW(L"TicketPricing",L"Enabled",value?L"1":L"0",TicketPricingNative::ini);}
static void Tick(bool paused=false){TicketPricingNative::nextPoll=0;TicketPricingNative::Tick(GetModuleHandleW(nullptr),paused,Log);}
int main(){using namespace TicketPricingNative;
 GetFullPathNameW(L"jpog-tools\\build\\pricing-adapter-test.ini",MAX_PATH,ini,nullptr);
 initialized=supported=true;getPark=getInfo=getPlayer=getClock=Object;
 population=reinterpret_cast<Number>(Guests);capacity=reinterpret_cast<Number>(Capacity);
 price=reinterpret_cast<Number>(Fee);limit=reinterpret_cast<Number>(Limit);toggleState=reinterpret_cast<Number>(Open);
 seconds=reinterpret_cast<Clock>(Seconds);change=reinterpret_cast<TicketPricingNative::Change>(::Change);
 Enabled(false);Tick();Check(fee==200&&changes==0,"Off switch prevents native fee changes");
 Enabled(true);Tick();parkSeconds=300;Tick();Check(fee==210&&changes==1,"On switch reaches the native fee-change adapter after observation");
 Enabled(false);parkSeconds=600;guests=90;Tick();Check(fee==210&&changes==1,"Turning pricing off preserves the current manually controllable fee");
 Enabled(true);parkSeconds=900;Tick();Check(fee==210,"Re-enabling starts a fresh observation window");
 parkSeconds=1080;Tick();Check(fee==200&&changes==2,"Sustained lower attendance reaches the adapter as a decrease");
 parkSeconds=2000;guests=0;Tick(true);Check(fee==200&&changes==2,"Paused park cannot invoke native price changes");
 parkSeconds=3000;openState=2;Tick();Check(fee==200&&changes==2,"Closed park cannot invoke native price changes");
 openState=3;fee=777;parkSeconds=4000;Tick();Check(fee==777&&changes==2,"Manual fee change is respected and restarts observation");
 Enabled(false);WritePrivateProfileStringW(L"TicketPricing",L"Telemetry",L"1",ini);parkSeconds=5000;Tick();
 Check(fee==777&&changes==2,"Read-only telemetry does not enable automatic pricing");
 puts("Adapter calls are mocked; this verifies switch wiring, not game economics.");
}
