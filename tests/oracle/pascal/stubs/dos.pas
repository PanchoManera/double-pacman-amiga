{ DOS stub for the oracle. Replaces Borland DOS.
  GetTime advances one hundredth of a second every 4 calls, so that the
  calibration of the original main block (getAverageTicks) terminates; its
  result only feeds wait_ms, which is hooked (patch P2). GetDate returns a
  fixed date. Interrupt vectors are no-ops.
  Port[] is an object with a default array property: writes to the VGA DAC
  ($3C8 index, $3C9 R, G, B with auto-increment) are decoded and every
  complete triple becomes 'E setcol <indice> <r> <g> <b>' (TRACE-SPEC v2);
  this is exactly what setCOL of PACMAN.PAS writes. The PIC mask ($21) and
  any other port are ignored.
  This unit does NOT export Random/Randomize (FSPRITE3 does). }
unit dos;

{$mode objfpc}

interface

type
  Registers = record
    case integer of
      0 : (AX, BX, CX, DX, BP, SI, DI, DS, ES, Flags : word);
      1 : (AL, AH, BL, BH, CL, CH, DL, DH : byte);
  end;

  TPortSpace = object
    procedure wr(i : longint; v : byte);
    function  rd(i : longint) : byte;
    property pp[i : longint] : byte read rd write wr; default;
  end;

var
  Port     : TPortSpace;
  DosError : integer;

procedure GetTime(var Hour, Minute, Second, Sec100 : word);
procedure GetDate(var Year, Month, Day, DayOfWeek : word);
procedure GetIntVec(IntNo : byte; var Vector : pointer);
procedure SetIntVec(IntNo : byte; Vector : pointer);
procedure Intr(IntNo : byte; var Regs : Registers);
procedure MsDos(var Regs : Registers);

implementation

uses otrace;

var
  dac_index : byte;
  dac_sub   : byte;
  dac_rgb   : array[0..2] of byte;
  io_space  : array[0..$FFFF] of byte;
  time_calls : longint;

procedure TPortSpace.wr(i : longint; v : byte);
begin
  i := i and $FFFF;
  io_space[i] := v;
  if i = $3C8 then
  begin
    dac_index := v;
    dac_sub := 0;
  end
  else if i = $3C9 then
  begin
    dac_rgb[dac_sub] := v;
    inc(dac_sub);
    if dac_sub = 3 then
    begin
      otr_event('setcol ' + otr_i2s(dac_index) + ' ' + otr_i2s(dac_rgb[0]) + ' ' +
                otr_i2s(dac_rgb[1]) + ' ' + otr_i2s(dac_rgb[2]));
      dac_sub := 0;
      dac_index := byte(dac_index + 1);
    end;
  end;
end;

function TPortSpace.rd(i : longint) : byte;
begin
  rd := io_space[i and $FFFF];
end;

procedure GetTime(var Hour, Minute, Second, Sec100 : word);
var t : longint;
begin
  t := time_calls div 4;
  inc(time_calls);
  Hour := (t div 360000) mod 24;
  Minute := (t div 6000) mod 60;
  Second := (t div 100) mod 60;
  Sec100 := t mod 100;
end;

procedure GetDate(var Year, Month, Day, DayOfWeek : word);
begin
  Year := 1994; Month := 1; Day := 1; DayOfWeek := 6;
end;

procedure GetIntVec(IntNo : byte; var Vector : pointer);
begin
  Vector := nil;
end;

procedure SetIntVec(IntNo : byte; Vector : pointer);
begin
end;

procedure Intr(IntNo : byte; var Regs : Registers);
begin
end;

procedure MsDos(var Regs : Registers);
begin
end;

begin
  DosError := 0;
  dac_index := 0;
  dac_sub := 0;
  time_calls := 0;
end.
