{ FSPRITE3 stub for the oracle. The original unit only exists as
  reference/original/src/FSPRITE3.TPU. The interface below is inferred from
  its use in PACMAN.PAS / CICLO1.INC / PAC2.PAS and from the identifier table
  of the TPU (OnScreen_Part_Type = num:word @0, on:boolean @2, x:integer @3,
  y:integer @5, size 7; OS; OnScreen; Back; Mid; Act; SetGraph; ReadSprites;
  Compile; Show; GraphicScreen; ScreenPointer).

  Show emits 'E show <OS> <on>,<num>,<x>,<y> ...' with OnScreen[0..OS-1]
  (TRACE-SPEC v2) and draws nothing. In PACMAN.EXE the original Show
  (0501:1106) and its subroutines only READ OnScreen[] (DS:3022 base, 7-byte
  stride) and never call Random, so the stub changes nothing either.

  Random / Randomize are exported HERE so that they shadow System.Random in
  unit pac2 (which uses only Fsprite3) and in the main program (where
  FSPRITE3 is the last unit in the uses clause that declares them).
  Algorithm = Turbo Pascal 7 (docs/RNG-ORACLE.md, TRACE-SPEC):
    RandSeed := RandSeed * 134775813 + 1   (32 bits)
    Random   := (unsigned RandSeed * Range) shr 32
  Randomize takes RandSeed from the scenario 'seeds' list. }
unit fsprite3;

{$mode tp}

interface

uses otrace;

type
  GraphicScreen = array[0..199, 0..319] of byte;
  ScreenPointer = ^GraphicScreen;

  OnScreen_Part_Type = packed record
    num : word;
    on  : boolean;
    x   : integer;
    y   : integer;
  end;

  OnScreenType  = array[0..7] of OnScreen_Part_Type;
  POnScreenType = ^OnScreenType;

var
  OS       : byte;
  OnScreen : OnScreenType;
  Back,
  Mid      : ScreenPointer;
  Act      : GraphicScreen;
  RandSeed : longint;

procedure SetGraph;
procedure ReadSprites(FileName : string);
procedure Compile;
procedure Show;

function  Random(Range : word) : word;
procedure Randomize;

{ scenario seeds for Randomize }
procedure fsp_set_seeds(const s : array of longint; n : longint);

implementation

var
  seeds     : array[0..1023] of longint;
  nseeds    : longint;
  seed_next : longint;

procedure SetGraph;
begin
end;

procedure ReadSprites(FileName : string);
begin
end;

procedure Compile;
begin
end;

procedure Show;
var
  s : ansistring;
  k : integer;
begin
  s := 'show ' + otr_i2s(OS);
  for k := 0 to integer(OS) - 1 do
  begin
    s := s + ' ';
    if OnScreen[k].on then s := s + '1,' else s := s + '0,';
    s := s + otr_i2s(OnScreen[k].num) + ',' + otr_i2s(OnScreen[k].x) + ',' +
         otr_i2s(OnScreen[k].y);
  end;
  Writeln(otr_out, 'E ', s);
end;

{$R-}{$Q-}  { 32-bit wrap-around is the algorithm, not an error }
function Random(Range : word) : word;
var
  s : longword;
  r : word;
begin
  s := longword(RandSeed) * 134775813 + 1;
  RandSeed := longint(s);
  r := word((qword(s) * qword(Range)) shr 32);
  otr_event('random ' + otr_i2s(Range) + ' ' + otr_i2s(r));
  Random := r;
end;

procedure Randomize;
begin
  if nseeds > 0 then
  begin
    RandSeed := seeds[seed_next];
    if seed_next < nseeds - 1 then inc(seed_next);
  end
  else
    RandSeed := 0;
  otr_event('randomize');
end;

procedure fsp_set_seeds(const s : array of longint; n : longint);
var i : longint;
begin
  if n > High(seeds) + 1 then n := High(seeds) + 1;
  for i := 0 to n - 1 do seeds[i] := s[i];
  nseeds := n;
  seed_next := 0;
end;

begin
  OS := 0;
  FillChar(OnScreen, SizeOf(OnScreen), 0);
  New(Back);
  New(Mid);
  FillChar(Back^, SizeOf(GraphicScreen), 0);
  FillChar(Mid^, SizeOf(GraphicScreen), 0);
  FillChar(Act, SizeOf(Act), 0);
  RandSeed := 0;
  nseeds := 0;
  seed_next := 0;
end.
