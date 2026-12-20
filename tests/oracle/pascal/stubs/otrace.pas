{ Oracle trace sink shared by the stub units and the driver.
  Every name is prefixed with otr_ so that adding this unit to the uses
  clause of the original program cannot shadow any identifier that the
  original code resolves (see ../README.md, patch P1). }
unit otrace;

{$mode tp}

interface

type
  otr_proc = procedure;

var
  otr_out           : Text;
  otr_in_block      : boolean;
  otr_block_name    : string[32];
  otr_block_steps   : longint;
  { High byte of the code segment of the main program in the original
    TP7 executable. See README.md, patch P8. }
  otr_tp_stack_byte : byte;
  otr_iter_begin_hook,
  otr_iter_end_hook : otr_proc;
  { v2: programa completo (P6, P11, P12, P13) }
  otr_param1        : string;     { paramstr(1) del original: '', 'cheat', 'test' }
  otr_nivini        : byte;       { lo que leeria readln (nivini) en modo test }
  otr_pantalla_hook,              { getmem(Pantalla, ...) -> arena }
  otr_menu_begin_hook,
  otr_menu_end_hook,
  otr_epilogo_hook  : otr_proc;

procedure otr_open(const path : string);
procedure otr_line(const s : string);
procedure otr_event(const s : string);
procedure otr_wait(ms : word);
procedure otr_sound(hz : word);
procedure otr_nosound;
procedure otr_block_begin(const name : string);
procedure otr_block_end;
procedure otr_muestra_vidas;
procedure otr_iter_begin;
procedure otr_iter_end;
procedure otr_pantalla_hook_call;
procedure otr_menu_begin;
procedure otr_menu_end;
procedure otr_epilogo;
function  otr_i2s(v : longint) : string;

implementation

var
  otr_buf    : array[0..65535] of char;
  otr_opened : boolean;

function otr_i2s(v : longint) : string;
var s : string;
begin
  Str(v, s);
  otr_i2s := s;
end;

procedure otr_open(const path : string);
begin
  Assign(otr_out, path);   { '' = standard output }
  Rewrite(otr_out);
  SetTextBuf(otr_out, otr_buf, SizeOf(otr_buf));
  otr_opened := true;
end;

{ Un error de ejecucion del original (Runtime error 100/200 de TP7: nivel
  inicial >= 101 o 0 en modo test) termina el programa: se escribe
  'END runerror <codigo>' y el oraculo sale con codigo 0. }
procedure otr_exit;
begin
  if (ErrorAddr <> nil) and otr_opened then
  begin
    Writeln(otr_out, 'END runerror ', ExitCode);
    Close(otr_out);
    otr_opened := false;
    ErrorAddr := nil;
    ExitCode := 0;
  end;
end;

procedure otr_line(const s : string);
begin
  Writeln(otr_out, s);
end;

procedure otr_event(const s : string);
begin
  Writeln(otr_out, 'E ', s);
end;

procedure otr_wait(ms : word);
begin
  if otr_in_block then inc(otr_block_steps)
  else otr_event('wait ' + otr_i2s(ms));
end;

procedure otr_sound(hz : word);
begin
  if not otr_in_block then otr_event('sound ' + otr_i2s(hz));
end;

procedure otr_nosound;
begin
  if not otr_in_block then otr_event('nosound');
end;

procedure otr_block_begin(const name : string);
begin
  otr_in_block := true;
  otr_block_name := name;
  otr_block_steps := 0;
end;

procedure otr_block_end;
begin
  otr_in_block := false;
  otr_event('block ' + otr_block_name + ' ' + otr_i2s(otr_block_steps));
end;

procedure otr_muestra_vidas;
begin
  otr_event('muestra_vidas');
end;

procedure otr_iter_begin;
begin
  if Assigned(otr_iter_begin_hook) then otr_iter_begin_hook;
end;

procedure otr_iter_end;
begin
  if Assigned(otr_iter_end_hook) then otr_iter_end_hook;
end;

procedure otr_pantalla_hook_call;
begin
  if Assigned(otr_pantalla_hook) then otr_pantalla_hook;
end;

procedure otr_menu_begin;
begin
  if Assigned(otr_menu_begin_hook) then otr_menu_begin_hook;
end;

procedure otr_menu_end;
begin
  if Assigned(otr_menu_end_hook) then otr_menu_end_hook;
end;

procedure otr_epilogo;
begin
  if Assigned(otr_epilogo_hook) then otr_epilogo_hook;
end;

begin
  otr_in_block := false;
  otr_block_steps := 0;
  otr_tp_stack_byte := 17;
  otr_iter_begin_hook := nil;
  otr_iter_end_hook := nil;
  otr_param1 := '';
  otr_nivini := 1;
  otr_pantalla_hook := nil;
  otr_menu_begin_hook := nil;
  otr_menu_end_hook := nil;
  otr_epilogo_hook := nil;
  otr_opened := false;
  AddExitProc(otr_exit);
end.
