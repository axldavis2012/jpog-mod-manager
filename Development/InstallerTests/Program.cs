using JPOGModManager;
using System.Text.Json;
using System.Security.Cryptography;
static void Check(bool ok,string label) { if(!ok)throw new Exception(label);Console.WriteLine("PASS: "+label); }
string payload=Path.GetFullPath(args[0]);
string fixtures=Path.Combine(Path.GetTempPath(),"JPOGInstallerTests-"+Guid.NewGuid().ToString("N"));Directory.CreateDirectory(fixtures);
string Root(string name){string r=Path.Combine(fixtures,name);Directory.CreateDirectory(r);File.WriteAllText(Path.Combine(r,"SimJP.exe"),"fixture only");return r;}
string fresh=Root("fresh");RuntimeInstaller.InstallFiles(fresh,payload);
Check(File.Exists(Path.Combine(fresh,"dinput8.dll"))&&!RuntimeInstaller.ReadPricing(fresh),"Fresh install includes controller and defaults pricing OFF");
Check(File.ReadAllText(Path.Combine(fresh,"JPOGController.ini")).Contains("ModBrowserEnabled=1"),"Original setup enables Mods UI");
RuntimeInstaller.SetPricing(fresh,true);Check(RuntimeInstaller.ReadPricing(fresh),"Manager pricing ON round trip");
RuntimeInstaller.SetPricing(fresh,false);Check(!RuntimeInstaller.ReadPricing(fresh),"Manager pricing OFF round trip");
string existing=Root("existing");File.WriteAllText(Path.Combine(existing,"dinput8.dll"),"old DLL");
File.WriteAllText(Path.Combine(existing,"JPOGTools.ini"),"[TicketPricing]\r\nEnabled=1\r\nStep=25\r\n");
File.WriteAllText(Path.Combine(existing,"JPOGController.ini"),"[Controller]\r\nEnabled=0\r\nCursorSpeed=1234\r\n[Bindings]\r\nX=88\r\n");
File.WriteAllText(Path.Combine(existing,"d3d9.dll"),"reshade sentinel");Directory.CreateDirectory(Path.Combine(existing,"Data"));File.WriteAllText(Path.Combine(existing,"Data","DinoList.ini"),"roster sentinel");
string backup=RuntimeInstaller.InstallFiles(existing,payload,true);string ini=File.ReadAllText(Path.Combine(existing,"JPOGController.ini"));
Check(File.ReadAllText(Path.Combine(backup,"dinput8.dll"))=="old DLL","Existing DLL backup matches original");
Check(ini.Contains("ModBrowserEnabled=0")&&ini.Contains("ToolsEnabled=1")&&ini.Contains("CursorSpeed=1234")&&ini.Contains("X=88"),"Hammond features-only disables browser while preserving tuning/bindings");
Check(RuntimeInstaller.ReadPricing(existing)&&File.ReadAllText(Path.Combine(existing,"JPOGTools.ini")).Contains("Step=25"),"Update preserves pricing preference and tuning");
Check(File.ReadAllText(Path.Combine(existing,"d3d9.dll"))=="reshade sentinel"&&File.ReadAllText(Path.Combine(existing,"Data","DinoList.ini"))=="roster sentinel","ReShade and game Data remain unchanged");
string broken=Path.Combine(fixtures,"tampered-payload");Directory.CreateDirectory(broken);
foreach(string f in Directory.EnumerateFiles(payload,"*",SearchOption.AllDirectories)){string t=Path.Combine(broken,Path.GetRelativePath(payload,f));Directory.CreateDirectory(Path.GetDirectoryName(t)!);File.Copy(f,t);}
File.AppendAllText(Path.Combine(broken,"dinput8.dll"),"tampered");string target=Root("reject");bool rejected=false;
try{RuntimeInstaller.InstallFiles(target,broken);}catch(IOException){rejected=true;}
Check(rejected&&!File.Exists(Path.Combine(target,"dinput8.dll")),"Hash mismatch rejected before changing game files");
string rollback=Root("rollback");File.WriteAllText(Path.Combine(rollback,"dinput8.dll"),"restore me");File.WriteAllText(Path.Combine(rollback,"JPOGTools.dll"),"locked");bool failed=false;
using(var locked=new FileStream(Path.Combine(rollback,"JPOGTools.dll"),FileMode.Open,FileAccess.Read,FileShare.Read)){
 try{RuntimeInstaller.InstallFiles(rollback,payload);}catch(IOException){failed=true;}
}
Check(failed&&File.ReadAllText(Path.Combine(rollback,"dinput8.dll"))=="restore me"&&!File.Exists(Path.Combine(rollback,"JPOGModMenu.dll")),"Failed write restores earlier changed files");
Console.WriteLine("Fixtures retained: "+fixtures);

var original=GameIntegration.Detect(fresh);
Check(original.ControllerFound&&original.HudReady&&original.ToolsReady&&original.BrowserEnabled,"Detects actual x86 controller/HUD/tools exports in installed fixture");
File.WriteAllText(Path.Combine(fresh,"JPOGMods.exe"),"fixture launcher");
Check(Path.GetFileName(GameIntegration.Detect(fresh).Launcher)=="JPOGMods.exe","Original launch automatically selects existing asset launcher");
Check(Path.GetFileName(GameIntegration.Detect(fresh,true).Launcher)=="JPOGPlay.exe","Hammond launch bypasses asset loader even when present");
var featureMode=GameIntegration.Detect(existing,true);
Check(featureMode.HudReady&&featureMode.ToolsReady&&!featureMode.BrowserEnabled,"Features-only installation detected without enabling Mods");
var missing=Root("no-runtime");
Check(Path.GetFileName(GameIntegration.Detect(missing).Launcher)=="SimJP.exe"&&!GameIntegration.Detect(missing).HudReady,"Missing addon falls back to normal game without changing files");
File.WriteAllText(Path.Combine(missing,"dinput8.dll"),"another mod, not our export");
Check(!GameIntegration.Detect(missing).ControllerFound,"Unknown or malformed input DLL is not mistaken for our addon");
File.WriteAllText(Path.Combine(fresh,"JPOGController.ini"),"[Controller]\r\nEnabled=0\r\nModMenuEnabled=0\r\nToolsEnabled=0\r\n");
var disabled=GameIntegration.Detect(fresh);
Check(disabled.ControllerFound&&!disabled.ControllerEnabled&&!disabled.HudReady&&!disabled.ToolsReady,"Disabled addon components are reported as disabled");

foreach (string game in args.Skip(1)) {
 Console.WriteLine("READ-ONLY LIVE INSTALL DETECTION: "+game);
 foreach(string line in GameIntegration.Detect(game, game.Contains("TLD-JP",StringComparison.OrdinalIgnoreCase)).Report(game.Contains("TLD-JP",StringComparison.OrdinalIgnoreCase)))Console.WriteLine(line);
}

string MakeZip(string name, string prefix, bool tamper=false, bool duplicate=false, bool oversize=false) {
 string zip=Path.Combine(fixtures,name+".zip");
 using(var z=System.IO.Compression.ZipFile.Open(zip,System.IO.Compression.ZipArchiveMode.Create)) {
  foreach(string f in Directory.EnumerateFiles(payload,"*",SearchOption.AllDirectories)) {
   string relative=Path.GetRelativePath(payload,f).Replace('\\','/');
   var entry=z.CreateEntry(prefix+relative);using var dest=entry.Open();
   if(tamper&&relative=="dinput8.dll") {dest.Write(new byte[]{1,2,3});}
   else if(oversize&&relative=="dinput8.dll") {dest.Write(new byte[9*1024*1024]);}
   else {using var src=File.OpenRead(f);src.CopyTo(dest);}
  }
  var ignored=z.CreateEntry("DoNotInstall.txt");using(var writer=new StreamWriter(ignored.Open()))writer.Write("not part of runtime whitelist");
  if(duplicate) {var d=z.CreateEntry(prefix+"payload-sha256.json");using var writer=new StreamWriter(d.Open());writer.Write("{}");}
 }
 return zip;
}
string addonZip=MakeZip("standalone-addon","");
Check(RuntimeInstaller.IsGameplayPackage(addonZip),"Recognizes standalone gameplay addon ZIP");
string addonRoot=Root("addon-import");RuntimeInstaller.InstallPackage(addonRoot,addonZip);
Check(GameIntegration.Detect(addonRoot).HudReady&&!File.Exists(Path.Combine(addonRoot,"DoNotInstall.txt")),"Addon ZIP installs supported files only without requiring manager/game loader");
string bundledZip=MakeZip("manager-bundle","Runtime/");
Check(RuntimeInstaller.IsGameplayPackage(bundledZip),"Recognizes nested Runtime payload in combined manager ZIP");
string hammondRoot=Root("hammond-import");RuntimeInstaller.InstallPackage(hammondRoot,bundledZip,true);
Check(GameIntegration.Detect(hammondRoot,true).ToolsReady&&!GameIntegration.Detect(hammondRoot,true).BrowserEnabled,"Hammond ZIP import enables tools with Mods browser disabled");
string assetZip=Path.Combine(fixtures,"ordinary-asset.zip");using(var z=System.IO.Compression.ZipFile.Open(assetZip,System.IO.Compression.ZipArchiveMode.Create)){z.CreateEntry("Data/test.ini");}
Check(!RuntimeInstaller.IsGameplayPackage(assetZip),"Ordinary asset ZIP stays on existing mod import path");
string corruptZip=MakeZip("tampered-addon","Runtime/",tamper:true);string corruptRoot=Root("corrupt-import");bool corruptRejected=false;
try {RuntimeInstaller.InstallPackage(corruptRoot,corruptZip);}catch(IOException){corruptRejected=true;}
Check(corruptRejected&&!File.Exists(Path.Combine(corruptRoot,"dinput8.dll")),"Tampered addon rejected before modifying game files");
bool duplicateRejected=false;try{RuntimeInstaller.IsGameplayPackage(MakeZip("duplicate-addon","Runtime/",duplicate:true));}catch(IOException){duplicateRejected=true;}
Check(duplicateRejected,"Duplicate ZIP names rejected");
string largeRoot=Root("oversize-import");bool largeRejected=false;try{RuntimeInstaller.InstallPackage(largeRoot,MakeZip("oversized-addon","Runtime/",oversize:true));}catch(IOException){largeRejected=true;}
Check(largeRejected&&!File.Exists(Path.Combine(largeRoot,"dinput8.dll")),"Oversized addon payload rejected without changing game");

string embeddedRoot=Root("embedded-original");RuntimeInstaller.Install(embeddedRoot);
Check(GameIntegration.Detect(embeddedRoot).HudReady&&GameIntegration.Detect(embeddedRoot).BrowserEnabled,"Embedded addon installs without a Runtime folder beside the program");
string embeddedHammond=Root("embedded-hammond");RuntimeInstaller.Install(embeddedHammond,true);
Check(GameIntegration.Detect(embeddedHammond,true).ToolsReady&&!GameIntegration.Detect(embeddedHammond,true).BrowserEnabled,"Same embedded payload installs Hammond features-only setup");
Check(File.Exists(RuntimeInstaller.BundledGuide()),"Controller guide is available from embedded resources");

string allInOneZip=MakeZip("all-in-one-bundle","Development/Runtime/");
Check(RuntimeInstaller.IsGameplayPackage(allInOneZip),"Recognizes all-in-one ZIP development payload layout");
