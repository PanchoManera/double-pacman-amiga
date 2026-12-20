{ MULTITEC stub for the oracle. Same interface as
  reference/original/src/MULTITEC.PAS, but no INT 9 handler: Presionada[]
  is written by the oracle driver from the scenario 'keys' lines at the start
  of every main_loop2 iteration (before its WaitRetrace). }
unit multitec;

{$mode tp}

interface

var
  Presionada : array[0..127] of boolean;

procedure InstalarMT;
procedure DesinstalarMT;

implementation

procedure InstalarMT;
begin
  FillChar(Presionada, SizeOf(Presionada), False);
end;

procedure DesinstalarMT;
begin
end;

begin
  InstalarMT;
end.
