using System;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.Json;
using System.Threading.Tasks;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Windows.Forms;

sealed partial class Smoke:Form {
    [StructLayout(LayoutKind.Sequential)] struct R { public int X,Y,Right,Bottom; }
    [DllImport("user32")] static extern bool GetWindowRect(IntPtr h,out R r);
    [DllImport("user32")] static extern int GetWindowLongW(IntPtr h,int index);
    [DllImport("user32")] static extern bool SetWindowPos(IntPtr h,IntPtr after,int x,int y,int w,int height,uint flags);
    [DllImport("user32")] static extern bool PostMessage(IntPtr h,int msg,IntPtr wp,IntPtr lp);
    [DllImport("user32")] static extern IntPtr SendMessage(IntPtr h,int msg,IntPtr wp,IntPtr lp);
    [DllImport("user32")] static extern uint GetDpiForWindow(IntPtr h);
    [DllImport("user32")] static extern int GetWindowThreadProcessId(IntPtr h,out int pid);
    [DllImport("user32")] static extern bool GetMenuItemRect(IntPtr h,IntPtr menu,uint item,out R r);
    [DllImport("user32")] static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h,StringBuilder s,int n);
    [DllImport("user32",CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr h,StringBuilder s,int n);
    delegate bool Callback(IntPtr h,IntPtr l);
    [DllImport("user32")] static extern bool EnumWindows(Callback cb,IntPtr l);
    [DllImport("user32")] static extern IntPtr WindowFromPoint(Point p);
    [DllImport("user32")] static extern IntPtr GetAncestor(IntPtr h,int flags);
    [DllImport("user32")] static extern bool SetCursorPos(int x,int y);
    [DllImport("user32")] static extern void mouse_event(int flags,int x,int y,int data,UIntPtr extra);
    [DllImport("user32")] static extern bool ClientToScreen(IntPtr h,ref Point p);
    static readonly string root=Path.GetFullPath(".build/run-"+Guid.NewGuid().ToString("N"));
    static readonly string config=Path.Combine(root,"MagBox","settings.json");
    static readonly string multi=Path.Combine(root,"MagBox","boxes.json");
    static readonly string exe=Path.GetFullPath("dist/MagBox-2.3-x64/MagBox.exe");
    static readonly string picture=@"C:\Windows\Web\Wallpaper\ThemeC\img28.jpg";
    static readonly string sample=Path.Combine(root,"样例.txt");
    static readonly string folder=Path.Combine(root,"MagBox-"+Guid.NewGuid().ToString("N"));
    readonly string mode;
    bool dark;
    Process? child;
    IntPtr box;
    double scale;
    public Smoke(string m){
        mode=m;
        FormBorderStyle=FormBorderStyle.None;StartPosition=FormStartPosition.CenterScreen;ShowInTaskbar=false;
        Size=m is "multi" or "cross" or "gallery"?new Size(1340,820):new Size(900,800);DoubleBuffered=true;TopMost=true;
        Shown+=async (_,_)=>await Run();
    }
    protected override void OnPaint(PaintEventArgs e){
        using var brush=new LinearGradientBrush(ClientRectangle,dark?Color.FromArgb(72,95,110):Color.FromArgb(223,213,193),
            dark?Color.FromArgb(27,34,37):Color.FromArgb(128,170,168),40f);
        e.Graphics.FillRectangle(brush,ClientRectangle);
    }
    static IntPtr Find(Func<IntPtr,bool> match){
        IntPtr found=0;
        EnumWindows((h,_)=>{if(IsWindowVisible(h)&&match(h))found=h;return found==0;},0);
        return found;
    }
    static string ClassOf(IntPtr h){var s=new StringBuilder(90);GetClassName(h,s,90);return s.ToString();}
    static string Caption(IntPtr h){var s=new StringBuilder(300);GetWindowText(h,s,300);return s.ToString();}
    async Task<IntPtr> WaitFor(string name){
        for(int i=0;i<80;i++){
            var h=Find(h=>{GetWindowThreadProcessId(h,out int pid);return pid==child!.Id&&ClassOf(h)==name;});
            if(h!=0)return h;
            if(child!.HasExited)throw new Exception("Early exit "+child.ExitCode+" (close any existing version of MagBox)");
            await Task.Delay(90);
        }
        throw new Exception("No window "+name);
    }
    static void Check(bool ok,string label){
        if(!ok)throw new Exception("FAIL "+label);
        Console.WriteLine("PASS "+label);
    }
    static JsonElement States(){using var json=JsonDocument.Parse(File.ReadAllText(multi));return json.RootElement.GetProperty("Boxes").Clone();}
    static string[] Paths(int i=0){return States()[i].GetProperty("Paths").EnumerateArray().Select(v=>v.GetString()!).ToArray();}
    static void Shot(IntPtr h,string name,int margin=0){
        GetWindowRect(h,out var r);
        if(!Hit(h,new Point((r.X+r.Right)/2,(r.Y+r.Bottom)/2)))throw new Exception("Window obscured before screenshot");
        using var bitmap=new Bitmap(r.Right-r.X+2*margin,r.Bottom-r.Y+2*margin);
        using var g=Graphics.FromImage(bitmap);
        g.CopyFromScreen(r.X-margin,r.Y-margin,0,0,bitmap.Size);
        bitmap.Save("docs/"+name+".png",System.Drawing.Imaging.ImageFormat.Png);
    }
    Point At(int x,int y){
        GetWindowRect(box,out var r);
        return new(r.X+(int)Math.Round((x+12)*scale),r.Y+(int)Math.Round((y+12)*scale));
    }
    static bool Hit(IntPtr h,Point p)=>GetAncestor(WindowFromPoint(p),2)==h;
    static async Task GoTo(IntPtr h,Point p){
        if(!Hit(h,p))throw new Exception("Target obscured "+ClassOf(WindowFromPoint(p)));
        SetCursorPos(p.X,p.Y);await Task.Delay(120);
        if(!Hit(h,p)||Cursor.Position!=p)throw new Exception("Target or cursor changed");
    }
    static async Task Tap(IntPtr h,Point p,int flags=2){
        await GoTo(h,p);mouse_event(flags,0,0,0,0);await Task.Delay(55);
        mouse_event(flags*2,0,0,0,0);await Task.Delay(270);
    }

    static IntPtr Pack(Point p)=>(IntPtr)((p.Y<<16)|(p.X&65535));
    static async Task Input(IntPtr h,Point p,int msg=0x201){
        GetWindowRect(h,out var r);
        var lp=Pack(new Point(p.X-r.X,p.Y-r.Y));
        PostMessage(h,0x200,0,lp);
        await Task.Delay(80);
        if(msg!=0x200){
            PostMessage(h,msg,1,lp);
            PostMessage(h,msg+1,0,lp);
        }
        await Task.Delay(210);
    }
    async Task Options(){
        PostMessage(box,0x111,14,0);
        var options=await WaitFor("MagBox.Options");
        var p=Pack(new Point((int)(250*scale),(int)(34*scale)));
        PostMessage(options,0x201,1,p);PostMessage(options,0x202,0,p);
        await Task.Delay(400);Shot(options,"settings");
        PostMessage(options,0x10,0,0);await Task.Delay(360);
    }
    Process Launch(){
        var start=new ProcessStartInfo(exe){UseShellExecute=false};
        start.Environment["LOCALAPPDATA"]=root;
        start.Environment["MAGBOX_UI_TEST"]="1";
        return Process.Start(start)!;
    }
    async Task Run(){
        var saved=Cursor.Position;
        try{
            Directory.CreateDirectory(Path.GetDirectoryName(config)!);Directory.CreateDirectory("docs");
            Directory.CreateDirectory(folder);File.WriteAllText(sample,"MagBox");
            var work=Screen.PrimaryScreen!.WorkingArea;
            scale=GetDpiForWindow(Handle)/96d;
            SetWindowPos(Handle,-1,0,0,0,0,0x53);
            await Task.Delay(200);
            var files=new[]{picture,Path.GetFullPath("tests"),Path.GetFullPath("使用说明.txt"),
                @"C:\Windows\Web\Wallpaper\ThemeB\img24.jpg",exe,@"C:\Windows\Web\Wallpaper\ThemeA\img20.jpg",
                @"C:\Windows\explorer.exe",@"C:\Windows\Web\Wallpaper\ThemeD\img32.jpg",Path.GetFullPath("docs/empty.png")};
            if(mode=="idle"||mode=="drag"||mode=="desktop")files=[];
            if(mode=="edge"||mode=="explorer")files=[sample,folder];
            if(mode is "multi" or "cross")files=[picture,Path.GetFullPath("tests"),Path.GetFullPath("使用说明.txt"),exe,sample,folder];
            var state=new{Paths=files,Width=280,Height=280,X=(int)(Left+Width/2-scale*(mode is "multi" or "cross"?288:140)),Y=(int)(Top+Height/2-scale*140),
                Theme=1,Transparency=24,Size=44,Names=true,Locked=false,Pinned=mode!="desktop"};
            File.WriteAllText(config,JsonSerializer.Serialize(state));
            if(mode=="gallery")SeedGallery();
            var clock=Stopwatch.StartNew();
            child=Launch();box=await WaitFor("MagBox.Native");
            Console.WriteLine($"Window found after {clock.ElapsedMilliseconds}ms (poll interval 90ms)");
            await Task.Delay(1200);GetWindowRect(box,out var rect);
            Console.WriteLine($"wall {Bounds}, visible={IsWindowVisible(Handle)} style={GetWindowLongW(Handle,-20):x}. Box ({rect.X},{rect.Y}) style {GetWindowLongW(box,-20):x} center {ClassOf(WindowFromPoint(At(140,140)))}");
            Console.WriteLine($"DPI scale {scale}, size {(rect.Right-rect.X)/scale-24}x{(rect.Bottom-rect.Y)/scale-24}");
            Check((GetWindowLongW(box,-20)&0x08040080)==0x08000080,"tool window/no activate");
            if(mode=="idle"){
                Shot(box,"empty",28);
                using var second=Launch();
                Check(second.WaitForExit(4500)&&second.ExitCode==0&&!child.HasExited,"single instance");
                await Task.Delay(900);child.Refresh();var cpu=child.TotalProcessorTime;
                await Task.Delay(4000);child.Refresh();
                Console.WriteLine($"4s idle CPU {(child.TotalProcessorTime-cpu).TotalMilliseconds:F1}ms, WS {child.WorkingSet64/1048576d:F1} MiB, private {child.PrivateMemorySize64/1048576d:F1} MiB");
            }else if(mode=="visual"){
                PostMessage(box,0x2a3,0,0);await Task.Delay(380);
                Shot(box,"light",28);
                await Input(box,At(56,46),0x200);
                await Input(box,At(84,31));await Task.Delay(650);
                Shot(box,"preview",28);
                PostMessage(box,0x20a,360<<16,Pack(At(140,140)));await Task.Delay(280);Shot(box,"zoom",28);
                TopMost=false;Activate();await Task.Delay(120);
                await Input(box,At(256,24));await Options();
                dark=true;Invalidate();PostMessage(box,0x2a3,0,0);await Task.Delay(500);
                Shot(box,"dark",28);
                await Input(box,At(56,46),0x207);await Task.Delay(550);Shot(box,"preview-dark",28);
                await Input(box,At(256,24));
                await Task.Delay(600);Check(Paths().SequenceEqual(files),"v1 paths unchanged after preview/theme");
                child.Refresh();Console.WriteLine($"after image preview WS {child.WorkingSet64/1048576d:F1} MiB, private {child.PrivateMemorySize64/1048576d:F1} MiB");
            }else if(mode=="gallery")await Gallery();
            else if(mode is "multi" or "cross")await Multi(files);else await Interact();
        }catch(Exception ex){Console.WriteLine(ex);Environment.ExitCode=1;}
        finally{
            if(box!=0){
                var dlg=Find(h=>{GetWindowThreadProcessId(h,out int pid);return pid==child!.Id&&ClassOf(h)=="#32770";});
                if(dlg!=0){PostMessage(dlg,0x111,2,0);await Task.Delay(140);}
                PostMessage(box,0x1f,0,0);PostMessage(box,0x10,0,0);
                if(!child!.WaitForExit(3000)||child.ExitCode!=0){Console.WriteLine("Close failed");Environment.ExitCode=1;}
            }
            if(mode is "cross" or "drag" or "edge" or "explorer")SetCursorPos(saved.X,saved.Y);
            Close();
        }
    }
    [STAThread] static void Main(string[] args){
        Application.SetHighDpiMode(HighDpiMode.PerMonitorV2);Application.EnableVisualStyles();
        Application.Run(new Smoke(args.Length==0?"idle":args[0]));
    }

}
