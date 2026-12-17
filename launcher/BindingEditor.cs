namespace DriverSF;

// ReXGlue 0.15.0 key names and chord syntax (src/base/virtual_key.cpp and key_chord.cpp).
internal static class BindingEditor
{
    static readonly HashSet<string> Names = new(
        ("Backtick Minus Plus Comma Period Semicolon Slash Backslash LBracket RBracket Quote Escape Return Space Tab Backspace Delete Insert Home End PageUp PageDown Left Right Up Down Shift Control Ctrl Alt NumpadEnter NumpadPlus NumpadMinus NumpadStar NumpadSlash PrintScreen Pause CapsLock NumLock ScrollLock LMB RMB MMB Mouse4 Mouse5 WheelUp WheelDown").Split(' ')
        .Concat(Enumerable.Range(0,26).Select(i=>((char)('A'+i)).ToString()))
        .Concat(Enumerable.Range(0,10).Select(i=>i.ToString()))
        .Concat(Enumerable.Range(0,10).Select(i=>"Numpad"+i))
        .Concat(Enumerable.Range(1,24).Select(i=>"F"+i)),StringComparer.Ordinal);
    static string? Modifier(string s) => s switch {"Shift"=>"Shift","Ctrl" or "Control"=>"Ctrl","Alt"=>"Alt",_=>null};
    internal static bool Valid(string text) {
        foreach(var chord in text.Split(',')) {
            var token=chord.Trim();
            if(token.Length==0) continue;
            var parts=token.Split('+');
            if(!Names.Contains(parts[^1]))return false;
            var mods=new HashSet<string>(StringComparer.Ordinal);
            foreach(var part in parts[..^1]) {
                var mod=Modifier(part); if(mod==null)return false; mods.Add(mod);
            }
            if(Modifier(parts[^1]) is string own && mods.Contains(own))return false;
        }
        return true;
    }
    internal static string? FromKeys(Keys keys) {
        var key=keys&Keys.KeyCode;
        string? name=key switch {
            >=Keys.A and <=Keys.Z => key.ToString(),
            >=Keys.D0 and <=Keys.D9 => ((int)key-(int)Keys.D0).ToString(),
            >=Keys.NumPad0 and <=Keys.NumPad9 => "Numpad"+((int)key-(int)Keys.NumPad0),
            >=Keys.F1 and <=Keys.F24 => key.ToString(),
            Keys.Enter=>"Return", Keys.Back=>"Backspace", Keys.Space=>"Space", Keys.ShiftKey=>"Shift", Keys.ControlKey=>"Control", Keys.Menu=>"Alt",
            Keys.Oemtilde=>"Backtick", Keys.OemMinus=>"Minus", Keys.Oemplus=>"Plus", Keys.Oemcomma=>"Comma", Keys.OemPeriod=>"Period",
            Keys.OemSemicolon=>"Semicolon", Keys.OemQuestion=>"Slash", Keys.OemPipe=>"Backslash", Keys.OemOpenBrackets=>"LBracket", Keys.OemCloseBrackets=>"RBracket", Keys.OemQuotes=>"Quote",
            Keys.Add=>"NumpadPlus", Keys.Subtract=>"NumpadMinus", Keys.Multiply=>"NumpadStar", Keys.Divide=>"NumpadSlash",
            Keys.PrintScreen=>"PrintScreen", Keys.CapsLock=>"CapsLock", Keys.NumLock=>"NumLock", Keys.Scroll=>"ScrollLock",
            Keys.Escape or Keys.Tab or Keys.Delete or Keys.Insert or Keys.Home or Keys.End or Keys.PageUp or Keys.PageDown or Keys.Left or Keys.Right or Keys.Up or Keys.Down or Keys.Pause=>key.ToString(),
            _=>null
        };
        if(name==null)return null;
        var prefix="";
        if(keys.HasFlag(Keys.Shift)&&name!="Shift")prefix+="Shift+";
        if(keys.HasFlag(Keys.Control)&&name!="Control")prefix+="Ctrl+";
        if(keys.HasFlag(Keys.Alt)&&name!="Alt")prefix+="Alt+";
        return prefix+name;
    }
    internal sealed class CaptureDialog : Form
    {
        readonly Label prompt = new(){Dock=DockStyle.Fill,TextAlign=ContentAlignment.MiddleCenter,Text="Press a key or combination.\nClose this window to cancel."};
        internal string? Captured {get;private set;}
        internal CaptureDialog() {
            Text="Capture keyboard binding"; ClientSize=new Size(400,130); FormBorderStyle=FormBorderStyle.FixedDialog;
            StartPosition=FormStartPosition.CenterParent; MaximizeBox=false; MinimizeBox=false; KeyPreview=true;
            Controls.Add(prompt);
        }
        protected override bool ProcessCmdKey(ref Message msg, Keys keyData) {
            var key=keyData&Keys.KeyCode;
            if(key is Keys.ShiftKey or Keys.ControlKey or Keys.Menu) return base.ProcessCmdKey(ref msg,keyData);
            if(FromKeys(keyData) is string value) {Captured=value; DialogResult=DialogResult.OK;return true;}
            prompt.Text="Unsupported key. Try another key or close to cancel."; return true;
        }
        protected override void OnKeyUp(KeyEventArgs e) {
            base.OnKeyUp(e);
            if(e.KeyCode is Keys.ShiftKey or Keys.ControlKey or Keys.Menu && FromKeys(e.KeyData) is string value) {Captured=value;DialogResult=DialogResult.OK;}
        }
    }
}
