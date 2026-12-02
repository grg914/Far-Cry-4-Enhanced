#include "report_schedule.hpp"
using fc4native::ReportSchedule;
int main(){
    ReportSchedule a;if(a.tick(32,false)||a.arm(0)||a.arm(36001)||!a.arm(3)||a.arm(4))return 1;
    if(a.tick(0,false)||a.tick(32,true)||!a.tick(0,true)||a.tick(32,false)||a.pending())return 2;
    ReportSchedule b;if(!b.arm(100)||!b.tick(32,false)||b.tick(32,false))return 3;
    return 0;
}
