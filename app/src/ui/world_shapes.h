// The continents' outlines in degrees (longitude, latitude), from 84 north to 58 south: the region picker's map
// (social_region.inc) and the Social Theme's Network animation (background_fx.h) both draw them.
#ifndef WORLD_SHAPES_H
#define WORLD_SHAPES_H
#define WORLD_SHAPE(name,...) static const float name[]={__VA_ARGS__}
WORLD_SHAPE(shape_north_america,-168,66,-162,70,-141,70,-125,70,-110,68,-95,69,-85,70,-82,62,-70,62,-64,60,-56,53,-60,47,-66,44,-70,42,-74,39,-76,35,-81,31,-80,26,-82,29,-85,30,-90,29,-94,29,-97,26,-97,21,-94,18,-90,21,-87,21,-88,16,-84,15,-83,10,-78,9,-80,7,-85,10,-92,14,-96,16,-105,20,-106,23,-109,26,-113,31,-117,33,-121,35,-124,40,-124,48,-128,51,-133,56,-140,60,-147,61,-152,59,-158,57,-164,55,-160,59,-165,61,-166,64);
WORLD_SHAPE(shape_greenland,-45,60,-40,65,-22,70,-19,76,-25,82,-45,83,-60,82,-70,78,-60,75,-54,68,-51,63);
WORLD_SHAPE(shape_south_america,-78,8,-72,12,-67,11,-61,10,-57,6,-51,4,-50,0,-44,-2,-37,-5,-35,-8,-39,-15,-41,-22,-48,-26,-51,-31,-57,-36,-62,-39,-65,-43,-66,-48,-69,-52,-68,-55,-73,-53,-75,-47,-73,-40,-72,-32,-70,-22,-71,-17,-76,-13,-80,-6,-81,-3,-79,1,-77,4);
WORLD_SHAPE(shape_europe,-9,37,-9,43,-2,43,-1,46,-4,48,2,51,5,53,9,54,10,57,7,58,5,61,8,64,14,68,20,70,28,71,32,69,41,67,44,66,46,68,60,69,60,56,56,51,50,46,47,43,40,43,37,45,33,45,31,46,29,44,28,41,24,40,23,36,21,38,19,41,16,43,13,45,14,42,18,40,16,38,13,41,10,44,6,43,3,42,0,39,-1,37,-5,36);
WORLD_SHAPE(shape_britain,-5,50,1,51,1,53,-2,56,-3,58,-6,58,-5,55,-3,54,-5,52);
WORLD_SHAPE(shape_ireland,-10,52,-6,52,-6,55,-9,54);
WORLD_SHAPE(shape_iceland,-24,65,-22,64,-15,64,-14,66,-18,67);
WORLD_SHAPE(shape_africa,-17,15,-17,21,-13,27,-9,32,-6,35,-1,35,10,37,11,34,15,32,20,31,25,32,32,31,34,27,37,21,39,15,43,12,51,12,49,6,44,1,40,-3,39,-8,40,-15,36,-19,35,-24,32,-27,31,-30,26,-34,20,-35,18,-32,15,-26,12,-17,13,-11,12,-5,9,-1,10,4,6,4,4,6,-3,5,-8,4,-11,7,-15,10,-17,12);
WORLD_SHAPE(shape_madagascar,44,-25,47,-25,50,-16,49,-12,44,-16,43,-22);
WORLD_SHAPE(shape_asia,26,40,27,37,31,36.5f,36,36,35,33,34,31,35,28,38,22,42,15,44,12.5f,52,16,58,20,60,23,61,25,67,25,71,21,73,16,77,8,80,13,82,17,87,21,91,22,94,17,98,11,101,3,104,1.5f,104,9,109,12,107,17,106,20,110,21,117,23,121,28,122,31,119,35,121,37,118,39,122,40,125,39,126,34.5f,129,35.5f,129,39,131,43,136,46,140,49,141,53,137,54,140,57,143,59,152,59,156,61,156,57,157,51,162,55,163,60,170,60,179,63,179,69,170,70,160,70,150,72,140,73,128,73,114,74,105,77.5f,96,76,82,74,72,72,68,69,60,69,60,56,56,51,50,46,47,43,40,43,41,41,33,42,29,41);
WORLD_SHAPE(shape_japan,130,31,132,34,136,34,140,35,142,39,141,42,145,43,142,45,140,42,139,38,136,36,131,34);
WORLD_SHAPE(shape_sumatra,95,5,98,3,104,-3,106,-6,102,-4,98,0);
WORLD_SHAPE(shape_borneo,109,1,113,3,117,7,119,5,118,1,116,-4,111,-3);
WORLD_SHAPE(shape_philippines,120,18,122,18,124,13,126,8,124,6,122,10,120,14);
WORLD_SHAPE(shape_java,105,-7,108,-6.5f,113,-7,114,-8.5f,108,-8);
WORLD_SHAPE(shape_australia,114,-22,113,-26,115,-34,119,-34.5f,124,-33,129,-31.5f,134,-33,138,-35,140,-38,146,-39,150,-37.5f,153,-31,153,-25,149,-21,146,-18.5f,145,-14.5f,142.5f,-10.8f,141,-16,139,-17.5f,136,-15,136.5f,-12,131,-11.5f,129.5f,-15,125,-14,122,-18,119,-20);
WORLD_SHAPE(shape_tasmania,145,-41,148,-41,148,-43.5f,146,-43.5f);
WORLD_SHAPE(shape_new_zealand_north,173,-34.5f,176,-37.5f,178,-38,177,-39.5f,175,-41.5f,174.5f,-39.5f,174.8f,-37.5f);
WORLD_SHAPE(shape_new_zealand_south,172.7f,-40.6f,174,-41.8f,171,-44,170.5f,-46,167,-46.2f,166.5f,-45,170,-42.8f);
WORLD_SHAPE(shape_new_guinea,131,-1,135,-3.3f,138,-1.6f,141,-2.6f,145,-5,147.5f,-6,150.5f,-10.3f,147,-9.5f,143,-8.5f,141,-9,138,-8,137,-5,133,-4,131,-2.5f);
#undef WORLD_SHAPE
#define WORLD_NORTH 84.0f
#define WORLD_SOUTH -58.0f
#define WORLD_PART(shape) {shape, (int)(sizeof(shape) / sizeof(shape[0]) / 2)}
static const struct { const float* points; int count; } world_shapes[] = {
  WORLD_PART(shape_north_america), WORLD_PART(shape_greenland), WORLD_PART(shape_south_america), WORLD_PART(shape_europe), WORLD_PART(shape_britain), WORLD_PART(shape_ireland), WORLD_PART(shape_iceland), WORLD_PART(shape_africa), WORLD_PART(shape_madagascar), WORLD_PART(shape_asia), WORLD_PART(shape_japan), WORLD_PART(shape_sumatra), WORLD_PART(shape_borneo), WORLD_PART(shape_philippines), WORLD_PART(shape_java), WORLD_PART(shape_australia), WORLD_PART(shape_tasmania), WORLD_PART(shape_new_zealand_north), WORLD_PART(shape_new_zealand_south), WORLD_PART(shape_new_guinea)};
#undef WORLD_PART
#define WORLD_SHAPES ((int)(sizeof(world_shapes) / sizeof(world_shapes[0])))
#endif
