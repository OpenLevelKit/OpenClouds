// A tapered core, offset turrets and the remnant ice shelf. Coordinates are
// measured in cell radii along the wind, across it and in normalised height.
float2 rel = (XY-Cell.xy)*Cell.z;
float2 pCell = float2(dot(rel,Wind.xy),dot(rel,float2(-Wind.y,Wind.x)));
pCell.x -= Shape.z * (0.52*h*h-0.05);
float2 wobble = (cells.rg-0.5) * float2(0.68,0.74);
pCell += wobble + 0.27*(region.gb-0.5);
float towerH = h + 0.16*(cells.b-0.50) + 0.06*(region.b-0.5);
float2 trunkP = pCell*float2(1.32,1.09);
float trunk = length(float3(trunkP, 1.82*(towerH-0.24))) + 0.33*towerH;
float summit = length(float3((pCell-float2(-0.04,0.14))*float2(1.72,2.09),2.90*(towerH-0.61)));
float left = length(float3((pCell+float2(0.24,0.33))*float2(1.68,2.20),3.50*(towerH-0.48)));
float right = length(float3((pCell-float2(0.22,0.65))*float2(1.66,2.03),3.75*(towerH-0.37)));
float edge = min(min(trunk,summit),min(left,right));
float profile = 1.0-edge;
float shear = 0.78*Shape.z;
float3 iceShelf = float3((pCell.x-shear)*0.56,pCell.y*1.04,(towerH-0.833)*6.4);
float cap = 1.0-length(iceShelf);
float curl = (cells.g-0.5)*0.27 + (cells.b-0.56)*0.16;
float tower = max(profile - (1-Shape.x)*0.96,cap*0.66-(1-Shape.y)*0.8)+curl;
tower = smoothstep(-0.066,0.24,tower)*smoothstep(0,0.04,h)*(1-smoothstep(0.83,1,h));
tower *= max(Shape.x,Shape.y);
