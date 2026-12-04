-- Name: Fig
-- A little fruit bat plays tag with a firefly.
local W,Z=100,4
local H=math.min(60,(hub.height-44)//Z)
local sin,cos,pi=math.sin,math.cos,math.pi
local function round(v) return math.floor(v+0.5) end
local function clamp(v,a,b) return math.max(a,math.min(b,v)) end
local frame,age,state=0,0,"chase"
local x,y,vx,vy=27,H*0.43,0,0
local lampX,lampY,glow=68,H*0.58,0
local caught,phase=0,0
local function pose(s) state,age=s,0 end
local function nextLight()
  lampX=x<50 and 71 or 26
  lampY=H*(0.47+0.13*sin(frame*0.7))
end
local function light()
  return lampX+3*cos(frame*0.12),lampY+2*sin(frame*0.16)
end
local function update(e)
  if e~="tick" then return end
  frame,age=frame+1,age+1
  local tx,ty=light()
  if state=="chase" then
    if (x-tx)^2+(y-ty)^2<30 then
      caught=caught+1; glow=14; pose("twirl")
    end
  elseif state=="twirl" then
    tx=x+10*cos(age*pi/12); ty=y-9*sin(age*pi/12)
    if age>=24 then
      if caught%3==0 then pose("perch") else nextLight(); pose("chase") end
    end
  elseif state=="perch" then
    tx,ty=23,12
    if math.abs(x-tx)+math.abs(y-ty)<2 then pose("hang") end
  elseif state=="hang" then
    if age>=26 then nextLight(); pose("chase") end
    return
  end
  local dx,dy=tx-x,ty-y
  vx=vx+(clamp(dx*0.21,-2.3,2.3)-vx)*0.25
  vy=vy+(clamp(dy*0.23,-1.7,1.7)-vy)*0.26
  x,y=clamp(x+vx,16,84),clamp(y+vy,11,H-10)
  phase=phase+0.52+math.abs(vy)*0.08
  glow=math.max(0,glow-1)
end
local function view()
  local rows={}
  for i=1,H do rows[i]=string.rep("0",W) end
  local function span(py,a,b,ink)
    py,a,b=round(py),math.max(1,round(a)),math.min(W,round(b))
    if rows[py] and a<=b then rows[py]=rows[py]:sub(1,a-1)..string.rep(ink or "1",b-a+1)..rows[py]:sub(b+1) end
  end
  local function oval(cx,cy,a,b,ink)
    for i=math.ceil(cy-b),math.floor(cy+b) do
      local r=a*math.sqrt(math.max(0,1-((i-cy)/b)^2))
      span(i,cx-r,cx+r,ink)
    end
  end
  -- Forked roost and a crescent moon.
  for i=1,30 do
    local by=3+0.10*i
    span(by,i,i); span(by+1,i,i)
    if i<9 then span(11-i*0.6,i,i+1) end
  end
  oval(89,9,4,4); oval(91,8,3.7,3.7,"0")
  for i=1,8 do span(3+i*11%(H-8),6+i*17%89,6+i*17%89) end
  local lx,ly=light()
  if state=="chase" or glow>0 then
    local radius=glow>0 and (14-glow)*0.46+2 or 2+sin(frame*0.4)
    for d=-1,1,2 do
      span(ly,lx+d*radius,lx+d*radius); span(ly+d*radius,lx,lx)
    end
    span(ly,lx,lx)
  end
  local hanging=state=="hang"
  local bob=hanging and 0 or 0.6*sin(phase)
  local bank=hanging and 0 or vx*0.13
  for d=-1,1,2 do
    if hanging then
      oval(x+d*2,y+0.5,2.5,5)
      span(y-5,x+d*2,x+d*2); span(y-6,x+d*2,x+d*2)
    else
      -- Span each wing from shoulder to tip. Three scallops form the membrane.
      local width=12+2*cos(phase)
      for j=2,math.ceil(width) do
        local u=math.min(j/width,1)
        local arch=-4*sin(u*pi)
        local top=y+bob+arch+u*(8*sin(phase)+bank*d*9)-1.5
        local scallop=1-math.abs(sin(pi*u*3))
        local depth=(1-u)^0.6*(5.5+5*scallop)
        local px=x+d*j
        for k=round(top),round(top+depth) do span(k,px,px) end
        if u>0.23 and u<0.56 then span(top+2,px,px,"0") end
      end
    end
  end
  local flip=hanging and -1 or 1
  local cy=y+bob
  oval(x,cy+flip,4,4.5)
  for d=-1,1,2 do
    for i=0,3 do
      local cx=x+d*(2+i*0.45)
      span(cy-flip*(2+i),cx-(3-i)*0.5,cx+(3-i)*0.5)
    end
    oval(x+d*1.8,cy-flip,1,1.15,"0")
  end
  span(cy+flip,x-1,x+1,"0")
  if hanging then span(cy+6,x+6,x+8); span(cy+7,x+7,x+7); span(cy+8,x+6,x+8) end
  local mood={chase="Firefly tag",twirl="Got you!",perch="Back to the branch",hang="Upside-down nap"}
  return {
    {type="grid",x=0,y=24,cols=W,rows=H,scale=Z,cells=table.concat(rows)},
    {text="FIG",x=8,y=2},
    {text=mood[state],x=70,y=2,width=hub.width-78,align="right"},
  }
end
return {interval=100,render=function(e) update(e); return view() end}
