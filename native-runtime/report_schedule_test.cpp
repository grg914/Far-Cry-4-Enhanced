#include "report_schedule.hpp"
using fc4native::ReportSchedule;
int main(){
    ReportSchedule a;if(a.tick(32,false)||a.arm(0)||a.arm(36001)||!a.arm(3)||a.arm(4))return 1;
    if(a.tick(0,false)||a.tick(32,true)||!a.tick(0,true)||a.tick(32,false)||a.pending())return 2;
    ReportSchedule b;if(!b.arm(100)||!b.tick(32,false)||b.tick(32,false))return 3;
    // Publication mode preserves an identical requested Present budget
    // despite the temporal observation cap or completed constant sample.
    ReportSchedule c;if(!c.arm(5,true))return 4;
    for(unsigned i=0;i<4;++i)if(c.tick(32,false)||!c.pending())return 5;
    if(!c.tick(32,false)||c.pending()||c.tick(32,false))return 6;
    ReportSchedule d;if(!d.arm(2,true)||d.tick(0,true)||!d.tick(0,true))return 7;
    return 0;
}
