{ CRT stub for the oracle. Replaces Borland CRT.
  - Sound / NoSound      -> 'E sound <hz>' / 'E nosound' (suppressed inside
                            sonido_fantasma / me_cagastes blocks, TRACE-SPEC).
  - Delay                -> 'E wait <ms>' (not used by the game loop).
  - GotoXY + Write       -> Output is redirected to a capture driver; every
                            Write/Writeln statement on Output becomes
                            'E text <x> <y> <cadena>' with the cursor position
                            where the text starts. The cursor then advances.
  - KeyPressed           -> 'E keypressed' and true (only reached by the
                            'repeat until keypressed' of muestra_final).
  - TextMode             -> 'E textmode <modo>', cursor a (1,1).
  Nothing here touches game state. }
unit crt;

{$mode tp}

interface

uses otrace;

const
  Black = 0; Blue = 1; Green = 2; Cyan = 3; Red = 4; Magenta = 5; Brown = 6;
  LightGray = 7; DarkGray = 8; LightBlue = 9; LightGreen = 10; LightCyan = 11;
  LightRed = 12; LightMagenta = 13; Yellow = 14; White = 15; Blink = 128;
  BW40 = 0; CO40 = 1; BW80 = 2; CO80 = 3; Mono = 7; Font8x8 = 256;

var
  TextAttr    : byte;
  DirectVideo : boolean;
  CheckSnow   : boolean;
  CheckBreak  : boolean;
  LastMode    : word;
  WindMin,
  WindMax     : word;

procedure Sound(hz : word);
procedure NoSound;
procedure Delay(ms : word);
procedure GotoXY(x, y : byte);
function  WhereX : byte;
function  WhereY : byte;
procedure ClrScr;
procedure ClrEol;
procedure TextColor(c : byte);
procedure TextBackground(c : byte);
procedure TextMode(mode : integer);
procedure Window(x1, y1, x2, y2 : byte);
function  KeyPressed : boolean;
function  ReadKey : char;
procedure HighVideo;
procedure LowVideo;
procedure NormVideo;
procedure AssignCrt(var f : Text);

implementation

var
  cur_x, cur_y : byte;

procedure Sound(hz : word);
begin
  otr_sound(hz);
end;

procedure NoSound;
begin
  otr_nosound;
end;

procedure Delay(ms : word);
begin
  otr_wait(ms);
end;

procedure GotoXY(x, y : byte);
begin
  cur_x := x;
  cur_y := y;
end;

function WhereX : byte;
begin
  WhereX := cur_x;
end;

function WhereY : byte;
begin
  WhereY := cur_y;
end;

procedure ClrScr;
begin
  cur_x := 1;
  cur_y := 1;
end;

procedure ClrEol;
begin
end;

procedure TextColor(c : byte);
begin
  TextAttr := (TextAttr and $70) or (c and $8F);
end;

procedure TextBackground(c : byte);
begin
  TextAttr := (TextAttr and $8F) or ((c and 7) shl 4);
end;

procedure TextMode(mode : integer);
begin
  LastMode := mode;
  otr_event('textmode ' + otr_i2s(mode));
  cur_x := 1;
  cur_y := 1;
end;

procedure Window(x1, y1, x2, y2 : byte);
begin
  cur_x := 1;
  cur_y := 1;
end;

function KeyPressed : boolean;
begin
  otr_event('keypressed');
  KeyPressed := true;
end;

function ReadKey : char;
begin
  ReadKey := #13;
end;

procedure HighVideo;
begin
end;

procedure LowVideo;
begin
end;

procedure NormVideo;
begin
end;

{ ---- Output capture driver ---- }

procedure emit_text(var t : TextRec);
var
  s : string;
  i : longint;
begin
  if t.BufPos = 0 then exit;
  s := '';
  for i := 0 to t.BufPos - 1 do
  begin
    if (t.BufPtr^[i] = #13) or (t.BufPtr^[i] = #10) then
    begin
      if s <> '' then
      begin
        otr_event('text ' + otr_i2s(cur_x) + ' ' + otr_i2s(cur_y) + ' ' + s);
        inc(cur_x, length(s));
        s := '';
      end;
      if t.BufPtr^[i] = #10 then
      begin
        cur_x := 1;
        inc(cur_y);
      end;
    end
    else
      s := s + t.BufPtr^[i];
  end;
  if s <> '' then
  begin
    otr_event('text ' + otr_i2s(cur_x) + ' ' + otr_i2s(cur_y) + ' ' + s);
    inc(cur_x, length(s));
  end;
  t.BufPos := 0;
end;

procedure CrtInOut(var t : TextRec);
begin
  if t.Mode = fmOutput then emit_text(t)
  else
  begin
    t.BufPos := 0;
    t.BufEnd := 0;
  end;
end;

procedure CrtClose(var t : TextRec);
begin
  if t.Mode = fmOutput then emit_text(t);
  t.Mode := fmClosed;
end;

procedure CrtOpen(var t : TextRec);
begin
  t.InOutFunc := @CrtInOut;
  t.FlushFunc := @CrtInOut;
  t.CloseFunc := @CrtClose;
end;

procedure AssignCrt(var f : Text);
begin
  Assign(f, '');
  TextRec(f).OpenFunc := @CrtOpen;
end;

begin
  TextAttr := 7;
  DirectVideo := true;
  CheckSnow := false;
  CheckBreak := true;
  LastMode := CO80;
  cur_x := 1;
  cur_y := 1;
  AssignCrt(Output);
  Rewrite(Output);
end.
