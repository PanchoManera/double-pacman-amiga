program ai_oracle;
{$mode tp}
type tipo_pacman=record px,py:word;dx,dy:shortint;end;
var chosen:word;
function random(n:word):word;begin random:=chosen mod n;end;
procedure normal (a,b,i,d : boolean; var direccion : byte; m,p : tipo_pacman);
begin;
         if (not(a) and
            not(b)  and
            d       and
            not(i))          then
                                   direccion := 4;

         if (not(a) and
            not(b)  and
            not(d)  and
            i)          then
                                   direccion := 3;


         if (a and
            not(b)  and
            not(d)  and
            not(i))          then
                                   direccion := 1;

         if (not(a) and
            b       and
            not(d)  and
            not(i))          then
                                   direccion := 2;


         if (not(a) and
            b       and
            d       and
            not(i))          then
                                   if m.dx = 0 then direccion := 4
                                   else
                                       direccion := 2;

         if (not(a) and
            b       and
            not(d)  and
            i)               then
                                   if m.dx = 0 then direccion := 3
                                   else
                                       direccion := 2;


         if (a      and
            not(b)  and
            not(d)  and
            i)               then
                                   if m.dx = 0 then direccion := 3
                                   else
                                       direccion := 1;


         if (a      and
            not(b)  and
            d       and
            not(i))          then
                                   if m.dx = 0 then direccion := 4
                                   else
                                       direccion := 1;



         if (not(a) and
            b       and
            d       and
            i)               then
                                      begin;


                                        direccion := random(2) + 1;
                                        case direccion of
                                             1 : if m.px < p.px then direccion := 4
                                                    else
                                                        direccion := 3;


                                             2 : if m.py < p.py then direccion := 2
                                                    else
                                                        if m.px < p.px then direccion := 4
                                                       else
                                                         direccion := 3;
                                        end;
                                      end;



         if (a      and
            not(b)  and
            d       and
            i)               then
                                      begin;
                                        direccion := random(2) + 1;
                                        case direccion of
                                             1 : if m.px < p.px then direccion := 4
                                                    else
                                                        direccion := 3;

                                             2 : if m.py > p.py then direccion := 1
                                                    else
                                                        if m.px < p.px then direccion := 4
                                                       else
                                                         direccion := 3;

                                        end;
                                      end;


         if (a     and
            b      and
            not(d) and
            i)               then
                                      begin;
                                        direccion := random(2) + 1;
                                        case direccion of
                                             1 : if m.py < p.py then direccion := 2
                                                    else
                                                        direccion := 1;

                                             2 : if m.px > p.px then direccion := 3
                                                    else
                                                        if m.py < p.py then direccion := 2
                                                       else
                                                         direccion := 1;
                                        end;
                                      end;



         if (a      and
             b      and
             d      and
             not(i))         then
                                      begin;
                                        if ((m.px = 154) and (m.py = 171)) then direccion := 1
                                         else
                                           begin;
                                             direccion := random(2) + 1;
                                             case direccion of
                                                 1 : if m.py < p.py then direccion := 2
                                                        else
                                                            direccion := 1;

                                                 2 : if m.px < p.px then direccion := 4
                                                         else
                                                             if m.py < p.py then direccion := 2
                                                            else
                                                              direccion := 1;
                                             end;
                                           end;
                                      end;


         if (a      and
             b      and
             d      and
             i)               then
                                      begin;
                                                direccion := random(2) + 1;
                                                case direccion of
                                                    1 : if m.py < p.py then direccion := 2
                                                           else
                                                               direccion := 1;
                                                    2 : if m.px < p.px then direccion := 4
                                                           else
                                                               direccion := 3;
                                                end;
                                      end;



         if ((m.px = 154) and (m.py = 81)) then direccion := 1;

END;











procedure cagado (a,b,i,d : boolean; var direccion : byte; m,p : tipo_pacman);
begin;

         if (not(a) and
            not(b)  and
            d       and
            not(i))          then
                                   direccion := 4;

         if (not(a) and
            not(b)  and
            not(d)  and
            i)          then
                                   direccion := 3;


         if (a and
            not(b)  and
            not(d)  and
            not(i))          then
                                   direccion := 1;

         if (not(a) and
            b       and
            not(d)  and
            not(i))          then
                                   direccion := 2;





         if (not(a) and
            b       and
            d       and
            i)          then
                          begin;
                            direccion := random(2) + 1;
                            case direccion of
                                 1 : if m.px < p.px then direccion := 3
                                        else
                                            direccion := 4;
                                 2 : if m.py > p.py then direccion := 2
                                        else
                                            if m.px < p.px then direccion := 3
                                           else
                                             direccion := 4;
                            end;
                          end;



         if (a      and
            not(b)  and
            d       and
            i)          then
                          begin;
                            direccion := random(2) + 1;
                            case direccion of
                                 1 : if m.px < p.px then direccion := 3
                                        else
                                            direccion := 4;
                                 2 : if m.py < p.py then direccion := 1
                                        else
                                            if m.px < p.px then direccion := 3
                                           else
                                             direccion := 4;
                            end;
                          end;


         if (a     and
            b      and
            not(d) and
            i)               then
                                      begin;
                                        direccion := random(2) + 1;
                                        case direccion of
                                             1 : if m.py < p.py then direccion := 1
                                                    else
                                                        direccion := 2;
                                             2 : if m.px < p.px then direccion := 3
                                                    else
                                                        if m.py < p.py then direccion := 1
                                                       else
                                                         direccion := 2;
                                        end;
                                      end;



         if (a      and
             b      and
             d      and
             not(i))         then
                                      begin;
                                        direccion := random(2) + 1;
                                        case direccion of
                                            1 : if m.py < p.py then direccion := 1
                                                   else
                                                       direccion := 2;
                                            2 : if m.px > p.px then direccion := 4
                                                    else
                                                        if m.py < p.py then direccion := 1
                                                       else
                                                         direccion := 2;
                                        end;
                                      end;


         if (a      and
             b      and
             d      and
             i)               then
                                      begin;
                                        direccion := random(2) + 1;
                                        case direccion of
                                            1 : if m.py < p.py then direccion := 1
                                                   else
                                                       direccion := 2;
                                            2 : if m.px < p.px then direccion := 3
                                                   else
                                                       direccion := 4;
                                        end;
                                      end;


         if (not(a) and
            b       and
            d       and
            not(i))          then
                                   if m.dx = 0 then direccion := 4
                                   else
                                       direccion := 2;

         if (not(a) and
            b       and
            not(d)  and
            i)               then
                                   if m.dx = 0 then direccion := 3
                                   else
                                       direccion := 2;


         if (a      and
            not(b)  and
            not(d)  and
            i)               then
                                   if m.dx = 0 then direccion := 3
                                   else
                                       direccion := 1;


         if (a      and
            not(b)  and
            d       and
            not(i))          then
                                   if m.dx = 0 then direccion := 4
                                   else
                                       direccion := 1;

END;

































procedure ojitos (a,b,i,d : boolean; var direccion : byte; m,p : tipo_pacman);
begin;
         if (not(a) and
            not(b)  and
            d       and
            not(i))          then
                                   direccion := 4;

         if (not(a) and
            not(b)  and
            not(d)  and
            i)          then
                                   direccion := 3;


         if (a and
            not(b)  and
            not(d)  and
            not(i))          then
                                   direccion := 1;

         if (not(a) and
            b       and
            not(d)  and
            not(i))          then
                                   direccion := 2;



         if (not(a) and
            b       and
            d       and
            not(i))          then
                                   if m.dx = 0 then direccion := 4
                                   else
                                       direccion := 2;

         if (not(a) and
            b       and
            not(d)  and
            i)               then
                                   if m.dx = 0 then direccion := 3
                                   else
                                       direccion := 2;


         if (a      and
            not(b)  and
            not(d)  and
            i)               then
                                   if m.dx = 0 then direccion := 3
                                   else
                                       direccion := 1;


         if (a      and
            not(b)  and
            d       and
            not(i))          then
                                   if m.dx = 0 then direccion := 4
                                   else
                                       direccion := 1;



         if (not(a) and
            b       and
            d       and
            i)               then
                                      begin;
                                        if m.px = 154 then direccion := 2
                                            else
                                                 begin;
                                                       direccion := random(2) + 1;
                                                       case direccion of
                                                            1 : if m.px < 154 then direccion := 4
                                                                   else
                                                                       direccion := 3;


                                                            2 : if m.py < 81 then direccion := 2
                                                                   else
                                                                       if m.px < 154 then direccion := 4
                                                                      else
                                                                        direccion := 3;
                                                       end;
                                                 end;
                                      end;



         if (a      and
            not(b)  and
            d       and
            i)               then
                                      begin;
                                        if m.px = 154 then direccion := 1
                                            else
                                                 begin;
                                                       direccion := random(2) + 1;
                                                       case direccion of
                                                            1 : if m.px < 154 then direccion := 4
                                                                   else
                                                                       direccion := 3;

                                                            2 : if m.py > 81 then direccion := 1
                                                                   else
                                                                       if m.px < 154 then direccion := 4
                                                                      else
                                                                        direccion := 3;

                                                       end;
                                                 end;
                                      end;


         if (a     and
            b      and
            not(d) and
            i)               then
                                      begin;
                                        if m.py = 81 then direccion := 3
                                            else
                                                 begin;
                                                      direccion := random(2) + 1;
                                                      case direccion of
                                                           1 : if m.py < 81 then direccion := 2
                                                                  else
                                                                      direccion := 1;

                                                           2 : if m.px > 154 then direccion := 3
                                                                  else
                                                                      if m.py < 81 then direccion := 2
                                                                     else
                                                                       direccion := 1;
                                                      end;
                                                 end;
                                      end;



         if (a      and
             b      and
             d      and
             not(i))         then
                                      begin;
                                        if m.py = 81 then direccion := 4
                                            else
                                                 begin;
                                                       direccion := random(2) + 1;
                                                       case direccion of
                                                           1 : if m.py < 81 then direccion := 2
                                                                  else
                                                                      direccion := 1;

                                                           2 : if m.px < 154 then direccion := 4
                                                                   else
                                                                       if m.py < 81 then direccion := 2
                                                                      else
                                                                        direccion := 1;
                                                       end;
                                                 end;
                                      end;


         if (a      and
             b      and
             d      and
             i)               then
                                      begin;
                                           direccion := random(2) + 1;
                                           case direccion of
                                               1 : if m.py < 81 then direccion := 2
                                                      else
                                                          direccion := 1;
                                               2 : if m.px < 154 then direccion := 4
                                                      else
                                                          direccion := 3;
                                           end;

                                           if m.py = 79 then
                                                   if m.px < 154 then direccion := 4
                                                      else direccion := 3;

                                           if m.px = 154 then
                                                   if m.py < 81 then direccion := 2
                                                      else direccion := 1;
                                      end;


         if ((m.px = 154) and (m.py = 63)) then direccion := 2;

         if ((m.py = 99) and (m.px > 108) and (m.px < 199)) then direccion := 3;
         if ( ((m.px = 110) or (m.px = 198)) and (m.py > 62) and (m.py < 100) ) then direccion := 1;

         if ((m.py = 63) and (m.px = 110))  then direccion := 4;
         if ((m.py = 63) and (m.px = 198))  then direccion := 3;

END;












var mask,cur,mode,xi,yi,pi,qi:word;d:byte;m,p:tipo_pacman;
const xs:array[0..2]of word=(0,13,27);ys:array[0..3]of word=(0,8,18,19);
begin
for mode:=0 to 1 do for mask:=0 to 15 do for cur:=0 to 3 do for xi:=0 to 2 do for yi:=0 to 3 do for pi:=0 to 2 do for qi:=0 to 3 do for chosen:=0 to 1 do begin
m.px:=(xs[xi]+1)*11;m.py:=(ys[yi]+1)*9;p.px:=(xs[pi]+1)*11;p.py:=(ys[qi]+1)*9;m.dx:=0;m.dy:=0;
case cur of 0:m.dy:=-1;1:m.dy:=1;2:m.dx:=-1;3:m.dx:=1;end;
d:=cur+1;
if mode=0 then normal((mask and 1)<>0,(mask and 2)<>0,(mask and 4)<>0,(mask and 8)<>0,d,m,p)
else cagado((mask and 1)<>0,(mask and 2)<>0,(mask and 4)<>0,(mask and 8)<>0,d,m,p);
writeln(mode,',',mask,',',cur,',',xs[xi],',',ys[yi],',',xs[pi],',',ys[qi],',',chosen,',',d-1);
end;
end.
