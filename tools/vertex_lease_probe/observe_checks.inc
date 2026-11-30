extern "C" int probe_observation_selftest(){
 using namespace input_observation;Counts row;uint32_t attrs[16][4]{};
 uint32_t values[3][4]={{0x80900000,20,2,3},{0x80910000,4,0,4},{0x8090000c,20,2,2}};
 std::memcpy(attrs,values,sizeof values);uint32_t indices[3]={0,1,2};
 record(0,5,7,1,0,attrs,3,indices,row);if(row.key_miss!=1)return 1;
 record(0,5,7,1,0,attrs,3,indices,row);if(row.same_frame!=1)return 2;
 record(1,5,7,1,0,attrs,3,indices,row);if(row.cross_frame!=1)return 3;
 *reinterpret_cast<volatile uint32_t*>(xbox_GetMemoryOffset()+0xF0900000ull)=1;
 record(2,5,7,1,0,attrs,3,indices,row);if(row.changed!=1)return 4;
 *reinterpret_cast<volatile uint32_t*>(xbox_GetMemoryOffset()+0x80920000ull)=1;
 record(3,5,7,1,0,attrs,3,indices,row);if(row.cross_frame!=2)return 5;
 record(3,5,7,1,1,attrs,3,indices,row);if(row.eligible!=5)return 6;
 attrs[0][0]=0x10000;attrs[2][0]=0x1000c;
 record(4,5,7,1,0,attrs,3,indices,row);if(row.guard_failed!=1)return 7;
 if(row.callbacks!=7||row.eligible!=6)return 8;
 std::printf("input observation counters: exact keys, same/cross flip, alias mutation, unrelated write, inline exclusion and unknown range pass\n");return 0;
}
