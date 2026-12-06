-- Name: Sprout
-- A totally innocent desk plant that leaps out of its pot the second you look away.
local moves={
  {"innocent",38,"Just a normal plant."},
  {"escape",30,"Freedom!!"},
  {"zoomies",52,"Desk zoomies!"},
  {"drum",46,"Pot solo! *bonk*"},
  {"pollen",44,"Achoo!! Pollen!"},
  {"bloom",44,"Look! I bloomed!"},
  {"rain",42,"Free shower!"},
  {"wave",34,"Hey! Hydrate!"},
  {"caught",48,"Act natural!!"},
  {"snooze",36,"Photosynthesizing..."},
}
local sin,cos,abs,pi=math.sin,math.cos,math.abs,math.pi
local function round(n) return math.floor(n+0.5) end
local function clamp(n,a,b) return math.max(a,math.min(b,n)) end

local potX=26
local visit,frame,age=1,0,0
local action,duration,caption=table.unpack(moves[1])
local calm,pinned,pinText,moodAlt=false,nil,nil,0
local moodMap={
  cheer={{"bloom",44,"Look! I bloomed!"},{"wave",34,"Yay!!"}},
  rain={{"rain",42,"Free shower!"},{"wave",34,"Love the rain!"}},
  hurry={{"zoomies",44,"Desk zoomies!"},{"wave",30,"Hurry up!"}},
  alert={{"pollen",44,"Achoo!! Pollen!"},{"zoomies",36,"Move!! Move!!"}},
  sleep={{"snooze",40,"Photosynthesizing..."}},
}
local embedSkip={drum=true,caught=true,escape=true}
local ambKeep={innocent=true,wave=true,bloom=true,pollen=true,zoomies=true}
local x,target,vx,yaw=potX,potX,0,1
local lift,squash,stride,potShake=0,1,0,0
local leafSpread,bloomSize,peekUp=0.6,0,0
local inPot,diving=true,false
local BANG={"11","11","11","00","11"}
local ZZZ={"1111","0010","0100","1111"}
local SPARK={"010","111","010"}

local function choose(name,frames,label,dest)
  action,duration,caption,age=name,frames,label,0
  target=dest or x
  diving=false
  if name=="innocent" or name=="snooze" then
    inPot=true; x=potX; target=potX; vx=0
  elseif name=="escape" then
    inPot=false; x=potX; target=50
  elseif name=="drum" then
    inPot=false; target=potX+15
  elseif name=="caught" then
    inPot=false; target=potX
  elseif name=="wave" or name=="rain" or name=="bloom" or name=="pollen" then
    inPot=false
  end
end

local function pickMood(m)
  local list=moodMap[m]
  moodAlt=moodAlt+1
  return list[(moodAlt-1)%#list+1]
end

local function set_mood(m,text)
  if m=="calm" then calm=true; pinned=nil; pinText=text; choose("innocent",140,text or "Just a normal plant.",potX)
  elseif m=="lively" then calm=false; pinned=nil; pinText=nil; age=duration
  elseif m=="idle" or not m then calm=false; pinned=nil; pinText=nil; age=duration
  elseif moodMap[m] then
    pinned=m; pinText=text
    local mm=pickMood(m)
    local dest=mm[1]=="zoomies" and 66 or mm[1]=="snooze" and potX or 58
    if inPot and mm[1]~="snooze" then x=50 end
    choose(mm[1],mm[2],text or mm[3],dest)
  else
    for _,mv in ipairs(moves) do if mv[1]==m then calm=false; pinned=nil; pinText=text; if inPot and m~="snooze" then x=50 end; choose(m,80,text or mv[3],x); return end end
  end
end

local function update(e,ctx)
  if e~="tick" then return end
  ctx=ctx or {}
  frame,age=frame+1,age+1
  if ctx.no_props and (inPot or action=="innocent" or action=="snooze" or action=="drum" or action=="caught") then
    inPot=false; diving=false; if x==potX then x=50 end; if action=="innocent" or action=="snooze" then action="wave" end
  end
  if age>=duration then
    if pinned and moodMap[pinned] then
      local mm=pickMood(pinned)
      local act=mm[1]
      if ctx.no_props and act=="snooze" then act="wave" end
      local dest=ctx.focus_x and clamp(ctx.focus_x,24,66) or (act=="zoomies" and 66 or act=="snooze" and potX or 58)
      choose(act,mm[2],pinText or mm[3],dest)
    elseif calm and action~="innocent" and not ctx.no_props then
      choose("innocent",140,"Just a normal plant.",potX)
    else
      local m
      for _=1,#moves do
        visit=visit%#moves+1
        m=moves[visit]
        if (not ctx.ambient or ambKeep[m[1]]) and (not ctx.embedded or not embedSkip[m[1]])
          and (not ctx.no_props or (m[1]~="innocent" and m[1]~="snooze" and m[1]~="drum" and m[1]~="caught" and m[1]~="escape")) then break end
      end
      local dest=ctx.focus_x and clamp(ctx.focus_x,24,66) or x
      if not ctx.focus_x then
        if m[1]=="zoomies" then dest=66
        elseif m[1]=="wave" or m[1]=="rain" or m[1]=="bloom" then dest=58
        elseif m[1]=="pollen" then dest=54 end
      end
      choose(m[1],m[2],m[3],dest)
    end
  end
  if ctx.focus_x and not inPot then
    target=clamp(ctx.focus_x,ctx.no_props and 22 or 44,66)
  end

  if action=="zoomies" then
    if age==18 then target=45
    elseif age==34 then target=66 end
  elseif action=="pollen" then
    if age==15 then vx=-(yaw>=0 and 1 or -1)*3.4; target=clamp(x-(yaw>=0 and 1 or -1)*16,45,66) end
  elseif action=="caught" then
    if age<7 then
      target=x
    elseif not inPot then
      target=potX
      if abs(x-potX)<5 then
        inPot=true; diving=true; x=potX; vx=0; potShake=10
      end
    elseif diving and age>34 then
      diving=false
      caption="...just a plant."
    end
  end

  if inPot then
    x=potX; vx=0
  else
    local delta=target-x
    local spd=action=="caught" and 2.5
      or action=="zoomies" and 2.2
      or action=="drum" and 2.0
      or action=="escape" and 1.7
      or 1.2
    local minX=(action=="escape" or action=="caught" or ctx.no_props) and 22 or (action=="drum" and potX+14 or 44)
    local wantVx=clamp(delta*0.24,-spd,spd)
    vx=vx+(wantVx-vx)*0.3
    x=clamp(x+vx,minX,66)
    stride=stride+abs(vx)*0.65
  end

  local face=abs(target-x)>1.5 and (target>x and 1 or -1) or yaw
  if ctx.focus_x and abs(ctx.focus_x-x)>6 and not inPot then face=ctx.focus_x>x and 1 or -1
  elseif action=="wave" or action=="rain" or action=="bloom" or inPot then face=0
  elseif action=="drum" then face=-1
  elseif action=="pollen" then face=x<55 and 1 or -1 end
  yaw=yaw+(face-yaw)*0.28

  local wantLift=0
  if action=="escape" then
    wantLift=age<18 and 15*sin(age*pi/18) or 0
  elseif action=="caught" and not inPot and age>=7 and abs(x-potX)<16 then
    wantLift=10*sin(clamp((16-abs(x-potX))/16,0,1)*pi)
  elseif action=="zoomies" then
    wantLift=2.8*abs(sin(stride*0.9))
  elseif action=="rain" then
    wantLift=4*abs(sin(frame*0.42))
  elseif action=="wave" then
    wantLift=2*abs(sin(frame*0.35))
  end
  lift=lift+(wantLift-lift)*0.4

  local wantSquash=action=="pollen" and (age<15 and 1.24 or age<21 and 0.72 or 1)
    or action=="escape" and (age>=18 and age<23 and 0.72 or 1)
    or action=="wave" and 1.1
    or 1
  squash=squash+(wantSquash-squash)*0.3

  local wantPeek=action=="innocent" and (age>12 and 1 or 0)
    or action=="snooze" and 0.55
    or 0
  peekUp=peekUp+(wantPeek-peekUp)*0.22

  local wantLeaf=action=="snooze" and 0.78
    or action=="innocent" and 0.65
    or action=="pollen" and (age<15 and 0.25 or 1.2)
    or action=="rain" and (0.7+0.4*sin(frame*0.5))
    or action=="wave" and (0.85+0.35*sin(frame*0.45))
    or 0.8
  leafSpread=leafSpread+(wantLeaf-leafSpread)*0.28

  local wantBloom=action=="bloom" and (age>6 and age<38 and 1 or 0) or 0
  bloomSize=bloomSize+(wantBloom-bloomSize)*0.22

  if action=="drum" and abs(x-(potX+15))<4 then
    potShake=sin(frame*1.9)*1.3
  elseif action=="escape" and age<10 then
    potShake=sin(age*1.8)*(10-age)*0.22
  elseif diving then
    potShake=sin(frame*2.2)*1.8
  else
    potShake=potShake*0.75
  end
end

local function draw_into(grid,opts)
  opts=opts or {}
  local rows=#grid
  local cols=opts.cols or #grid[1]
  local ground=opts.ground or (rows-6)

  local function span(y,a,b,ink)
    y,a,b=round(y),math.max(1,round(a)),math.min(cols,round(b))
    if grid[y] and a<=b then
      grid[y]=grid[y]:sub(1,a-1)..string.rep(ink or "1",b-a+1)..grid[y]:sub(b+1)
    end
  end
  local function rect(x1,y1,x2,y2,ink)
    for y=round(y1),round(y2) do span(y,x1,x2,ink) end
  end
  local function oval(cx,cy,rx,ry,ink)
    if rx<0.4 or ry<0.4 then return end
    for y=math.ceil(cy-ry),math.floor(cy+ry) do
      local dx=rx*math.sqrt(math.max(0,1-((y-cy)/ry)^2))
      span(y,cx-dx,cx+dx,ink)
    end
  end
  local function seg(x1,y1,x2,y2,w,ink)
    local n=math.max(abs(x2-x1),abs(y2-y1),1)
    for i=0,n do
      local u=i/n
      local px,py=x1+(x2-x1)*u,y1+(y2-y1)*u
      span(py,px-w,px+w,ink)
    end
  end
  local function stamp(px,py,shape)
    px,py=round(px),round(py)
    for i,line in ipairs(shape) do
      local y=py+i-1
      if y>=1 and y<=rows then
        for j=1,#line do
          if line:sub(j,j)=="1" then span(y,px+j-1,px+j-1) end
        end
      end
    end
  end

  local function drawLeaf(ox,oy,dx,dy,thick)
    local steps=10
    for i=1,steps do
      local u=i/steps
      local px=ox+dx*u
      local py=oy+dy*u-sin(u*pi)*2.2
      local r=sin(u*pi)*thick
      oval(px,py,r,math.max(0.8,r*0.75))
    end
    seg(ox+dx*0.18,oy+dy*0.18-0.6,ox+dx*0.72,oy+dy*0.72-1.2,0,"0")
  end

  local function drawPot(px)
    local topY=ground-14
    for dy=0,13 do
      local u=dy/13
      local half=9.5-u*3.0
      span(topY+dy,px-half,px+half)
    end
    span(topY+7,px-7.3,px+7.3,"0")
    span(topY+9,px-6.7,px+6.7,"0")
    rect(px-11,topY-3,px+11,topY)
    span(topY+1,px-9.5,px+9.5,"0")
  end

  if not opts.no_floor then span(ground,1,cols) end

  local px=potX+potShake
  local potTop=ground-17

  if action=="zoomies" and abs(vx)>1.1 then
    local dd=vx>0 and -1 or 1
    for i=1,2 do
      local p=(frame+i*5)%10
      oval(x+dd*(8+p*1.1),ground-2-p*0.25,math.max(0.7,2-p*0.15),math.max(0.6,1.6-p*0.12))
    end
  end

  if inPot and not opts.no_props then
    if diving then
      for d=-1,1,2 do
        local kick=sin(frame*1.1+d*pi)*3.2
        local fx=px+d*4.5+kick*0.4
        local fy=potTop-9.5+kick
        seg(px+d*3,potTop,fx,fy,1.1)
        oval(fx+d*1.5,fy-0.8,2.6,1.4)
      end
      drawPot(px)
      for d=-1,1,2 do
        seg(px+d*14,potTop+4,px+d*15,potTop+9,0)
      end
    else
      local hy=potTop+3-peekUp*5.5
      local sway=sin(frame*0.14)*(action=="innocent" and age<12 and 0.4 or 1.4)
      if peekUp>0.15 then
        oval(px,hy,6.8,5.8)
        local lookX=action=="innocent" and (sin(age*0.28)*1.3) or 0
        for d=-1,1,2 do
          local ex=px+d*2.7
          if action=="snooze" or frame%49<2 then
            span(hy-1,ex-1.5,ex+1.5,"0")
          else
            oval(ex,hy-1,1.7,1.9,"0")
            span(hy-1,ex+lookX,ex+lookX)
          end
        end
      end
      local stemY=peekUp>0.15 and (hy-5.5) or (potTop+1)
      local leafLift=action=="snooze" and -1.5 or (-7-leafSpread*3)
      seg(px,stemY+2,px+sway*0.4,stemY-4,1)
      drawLeaf(px+sway*0.4,stemY-3,-11*leafSpread+sway,leafLift,3.0)
      drawLeaf(px+sway*0.4,stemY-3,11*leafSpread+sway,leafLift,3.0)
      drawPot(px)
      if action=="snooze" then
        stamp(px+10,potTop-11-(frame%16)*0.4,ZZZ)
      end
    end
  else
    if not opts.no_props then drawPot(px) end

    local dir=yaw>=0 and 1 or -1
    local bloomTilt=bloomSize>0.65 and sin((age-18)*0.16)*4.5 or 0
    local inhaleShake=(action=="pollen" and age<15) and sin(frame*2.5)*1.1 or 0
    local bx=x+inhaleShake+bloomTilt*0.5
    local footY=ground-1-lift
    local bodyRx=7.5*(2-squash)*0.95+(action=="pollen" and age<15 and 1.6 or 0)
    local bodyRy=7.0*squash+(action=="pollen" and age<15 and 1.4 or 0)
    local bodyY=footY-5-bodyRy

    for d=-1,1,2 do
      local step=abs(vx)>0.2 and sin(stride)*d*3.2 or 0
      local fx=bx+d*3+step
      local fy=footY-math.max(0,step*0.6)
      seg(bx+d*2.5,bodyY+bodyRy-1,fx,fy,0.8)
      span(fy,fx-1.5,fx+1.5)
    end

    local drumHit=action=="drum" and abs(x-(potX+15))<4
    for d=-1,1,2 do
      local sx,sy=bx+d*(bodyRx-0.5),bodyY+1
      local ex,ey
      if drumHit then
        local beat=(frame+(d==1 and 3 or 0))%6<3 and -4 or 1
        ex=px+5+(d==1 and 2 or -3)
        ey=potTop+beat
      elseif action=="wave" or action=="escape" or action=="rain" then
        local wv=sin(frame*0.6+d*1.4)*4
        ex=sx+d*5.5; ey=sy-5+wv
      elseif action=="zoomies" or action=="caught" then
        ex=sx+d*5.5; ey=sy-3+sin(frame*0.8+d*pi)*3.5
      else
        ex=sx+d*4; ey=sy+2
      end
      seg(sx,sy,ex,ey,0.9)
      oval(ex,ey,1.4,1.4)
    end

    oval(bx,bodyY,bodyRx,bodyRy)

    local topX=bx+bloomTilt*0.8
    local topY=bodyY-bodyRy
    local flop=sin(frame*0.45)*2.2-vx*1.5
    seg(topX,topY+1,topX+flop*0.2,topY-3.5,1)
    drawLeaf(topX+flop*0.2,topY-3,-11*leafSpread+flop,-6.5-leafSpread*2.5,2.9)
    drawLeaf(topX+flop*0.2,topY-3,11*leafSpread+flop,-6.5-leafSpread*2.5,2.9)

    if bloomSize>0.1 then
      local flX=topX+bloomTilt*1.8
      local flY=topY-4-9.5*bloomSize
      seg(topX,topY-2,flX,flY+4,0.9)
      local pr=4.5*bloomSize
      for i=0,5 do
        local a=i*pi/3+frame*0.05
        oval(flX+cos(a)*pr*1.45,flY+sin(a)*pr*1.45,pr*0.56,pr*0.56)
      end
      oval(flX,flY,pr*0.72,pr*0.72,"0")
      oval(flX,flY,pr*0.36,pr*0.36)
    end

    local blink=frame%45<2
    local happy=action=="rain" or action=="wave" or (action=="bloom" and bloomSize>0.5)
    local panic=action=="caught" or (action=="pollen" and age<15)
    for d=-1,1,2 do
      local ex=bx+d*2.8+yaw*1.4
      local ey=bodyY-1
      if blink then
        span(ey,ex-1.5,ex+1.5,"0")
      elseif happy then
        span(ey,ex-1.6,ex+1.6,"0"); span(ey-1,ex-0.6,ex+0.6,"0")
      else
        local er=panic and 2.2 or 1.8
        oval(ex,ey,er,er,"0")
        span(ey,ex+yaw*0.7,ex+yaw*0.7)
      end
    end
    local mx=bx+yaw*1.6
    if action=="rain" or action=="escape" or (action=="pollen" and age>=15 and age<26) or (action=="caught" and age<12) then
      oval(mx,bodyY+3,2,1.8,"0")
    else
      span(bodyY+3,mx-1.8,mx+1.8,"0")
    end

    if drumHit and frame%6<3 then
      for i=-1,1 do
        local rx=px+i*6
        local ry=potTop-9-abs(i)*2
        seg(rx,ry,rx+i*2,ry-3,0)
      end
    elseif action=="pollen" and age>=15 then
      local t=age-15
      for i=1,6 do
        local px2=bx+dir*(8+t*1.6+i*3.2)
        local py2=bodyY-2+sin(t*0.4+i*1.7)*(3+t*0.35)-(i%3)*2
        if px2>=2 and px2<=(opts.no_sky and 84 or cols-2) then
          if i%2==0 then stamp(px2,py2,SPARK) else oval(px2,py2,1.1,1.1) end
        end
      end
    elseif action=="rain" then
      local cx,cy=bx,opts.no_sky and 17 or 8
      oval(cx-6,cy+1.5,5.5,3.2); oval(cx+6,cy+1.5,5.5,3.2)
      oval(cx-1,cy-0.5,6.5,4.2); oval(cx+3,cy,5,3.5)
      span(cy+4,cx-10,cx+10)
      span(cy-2,cx-3,cx-1,"0")
      for i=1,6 do
        local rx=cx-9+i*3
        local ry=cy+6+((frame*2+i*5)%math.max(1,bodyY-cy-14))
        seg(rx,ry,rx-1,ry+3,0.3)
      end
    elseif action=="caught" and age<12 then
      stamp(topY-14<2 and bx+11 or bx-1,math.max(2,topY-14<2 and topY-6 or topY-14),BANG)
    end
  end

  return grid
end
local function draw(opts)
  opts=opts or {}
  local cols,scale=opts.cols or 100,opts.scale or 4
  local x0,y0=opts.x or 0,opts.y or 24
  local rows=opts.rows or math.min(60,(hub.height-y0-20)//scale)
  local grid={}
  for i=1,rows do grid[i]=string.rep("0",cols) end
  draw_into(grid,opts)
  return {type="grid",x=x0,y=y0,cols=cols,rows=rows,scale=scale,cells=table.concat(grid)}
end
local function view()
  return {
    draw(),
    {text="SPROUT",x=8,y=2},
    {text=caption,x=70,y=2,width=hub.width-78,align="right"},
  }
end
return {
  name="Sprout",interval=100,step=update,draw=draw,draw_into=draw_into,set_mood=set_mood,
  anchor=function() return {x=round(x)} end,
  caption=function() return pinText or caption end,
  render=function(e) update(e); return view() end,
}
