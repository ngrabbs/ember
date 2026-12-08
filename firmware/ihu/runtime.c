#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "platform.h"
#ifndef IHU_STM32
#include "hardware/watchdog.h"
#include "hardware/structs/watchdog.h"
#endif
#include "app.h"
#include "runtime.h"
#include "runtime_contract.h"
#include "services.h"
#include "eps_readout.h"

/* One core, one application actor. Workers never access application globals. */
typedef struct {bool mode;uint8_t wanted;cf_frame frame;} can_call;
typedef struct {bool ok;mcp_state state;} can_reply;
typedef struct {enum ihu_sensor_op op;bool enable;} sensor_call;
typedef struct {uint16_t size;char text[IHU_RECORD_SIZE];} usb_record;
typedef struct {mcp_state state;uint8_t registers[7];} can_snapshot;
static const uint8_t observed_registers[]={0x0e,0x2a,0x29,0x28,0x1c,0x1d,0x2d};
static can_snapshot snapshot;
static uint32_t progress[IHU_TASKS],idle_progress;
static uint32_t can_drops,reply_drops,log_drops,record_overflows,can_high,command_high;
static bool can_ready,sensor_ready,app_ready,schedule_due;
static ihu_controls controls;
static TaskHandle_t app_handle;
static QueueHandle_t can_calls,can_replies,can_frames,sensor_calls,sensor_results,commands,replies,control_replies,logs;
#define STATIC_QUEUE(name,count,type) \
    static StaticQueue_t name##_control; \
    static uint8_t name##_storage[(count)*sizeof(type)]; \
    name=xQueueCreateStatic(count,sizeof(type),name##_storage,&name##_control); \
    configASSERT(name)
static uint32_t milliseconds(void){return ihu_milliseconds();}
static void checkin(unsigned who){taskENTER_CRITICAL();progress[who]=milliseconds();taskEXIT_CRITICAL();}
static void wake_app(void){if(app_handle)xTaskNotifyGive(app_handle);}
static void increment(uint32_t *p){taskENTER_CRITICAL();++*p;taskEXIT_CRITICAL();}
#ifdef IHU_STM32
void ihu_reboot(void){ihu_board_reset(0);}
void ihu_runtime_panic(unsigned reason){ihu_board_reset(0x49485500u|reason);}
#else
void ihu_reboot(void){watchdog_reboot(0,0,10);for(;;)tight_loop_contents();}
void ihu_runtime_panic(unsigned reason){
    watchdog_hw->scratch[0]=0x49485500u|reason;
    watchdog_reboot(0,0,10);
    for(;;)tight_loop_contents();
}
#endif
void vApplicationStackOverflowHook(TaskHandle_t task,char *name){(void)task;(void)name;ihu_runtime_panic(2);}
void vApplicationIdleHook(void){taskENTER_CRITICAL();idle_progress=milliseconds();taskEXIT_CRITICAL();}
static void copy_snapshot(mcp_state *s){taskENTER_CRITICAL();*s=snapshot.state;taskEXIT_CRITICAL();}
bool ihu_can_init(mcp_state *s){copy_snapshot(s);return s->ready;}
void ihu_can_poll_tx(mcp_state *s,uint32_t now){(void)now;copy_snapshot(s);}
uint8_t ihu_can_register(uint8_t reg){
    uint8_t value=0xff;
    taskENTER_CRITICAL();
    for(unsigned i=0;i<sizeof(observed_registers);i++)if(reg==observed_registers[i])value=snapshot.registers[i];
    taskEXIT_CRITICAL();return value;
}
static bool call_can(mcp_state *s,can_call *call){
    can_reply reply;
    /* Sole caller is the application actor; a missing completion is fatal,
     * never recycled into a later request with ambiguous identity. */
    if(xQueueSend(can_calls,call,0)!=pdPASS)ihu_runtime_panic(3);
    if(xQueueReceive(can_replies,&reply,pdMS_TO_TICKS(150))!=pdPASS)ihu_runtime_panic(4);
    *s=reply.state;return reply.ok;
}
bool ihu_can_mode(mcp_state *s,uint8_t mode){can_call call={.mode=true,.wanted=mode};return call_can(s,&call);}
bool ihu_can_send(mcp_state *s,const cf_frame *frame){can_call call={.frame=*frame};return call_can(s,&call);}
bool ihu_can_receive(mcp_state *s,cf_frame *frame){copy_snapshot(s);return xQueueReceive(can_frames,frame,0)==pdPASS;}
bool ihu_sensor_submit(enum ihu_sensor_op op,bool enable){sensor_call call={op,enable};return xQueueSend(sensor_calls,&call,0)==pdPASS;}
bool ihu_sensor_receive(ihu_sensor_result *r){return xQueueReceive(sensor_results,r,0)==pdPASS;}

/* Only the application actor builds fragmented printf records. USB and workers
 * may enqueue already complete records through the independent queues. */
static usb_record building;
static bool building_reply,discard_record,urgent_reply;
static void enqueue_record(const usb_record *r,bool reply){
    QueueHandle_t destination=reply?(urgent_reply?control_replies:replies):logs;
    if(xQueueSend(destination,r,0)!=pdPASS)increment(reply?&reply_drops:&log_drops);
}
void ihu_vprintf(bool reply,const char *fmt,va_list args){
    char part[IHU_RECORD_SIZE]={0};int length=vsnprintf(part,sizeof(part),fmt,args);
    if(length<0 || (size_t)length>=sizeof(part)){discard_record=true;increment(&record_overflows);}
    for(size_t i=0;part[i] && i<sizeof(part)-1;i++){
        char ch=part[i];
        if(!building.size)building_reply=reply;
        if(!discard_record){
            if(building.size<sizeof(building.text)-1)building.text[building.size++]=ch;
            else {discard_record=true;increment(&record_overflows);}
        }
        if(ch=='\n'){
            if(!discard_record){building.text[building.size]=0;enqueue_record(&building,building_reply);}
            building.size=0;discard_record=false;
        }
    }
}
static void usb_error(const char *message){
    usb_record record={0};int n=snprintf(record.text,sizeof(record.text),"REJECT reason=%s\n",message);
    if(n>0 && (size_t)n<sizeof(record.text)){record.size=(uint16_t)n;enqueue_record(&record,false);}
}
static StaticTask_t task_control[IHU_TASKS];
static TaskHandle_t handles[IHU_TASKS];
static StackType_t supervisor_stack[512],can_stack[1024],app_stack[2048],sensor_stack[512],schedule_stack[256],usb_stack[1024];
void ihu_runtime_status(void){
    uint32_t dropped_rx,dropped_reply,dropped_log,overflows,high_rx,high_command;
    taskENTER_CRITICAL();dropped_rx=can_drops;dropped_reply=reply_drops;dropped_log=log_drops;
    overflows=record_overflows;high_rx=can_high;high_command=command_high;taskEXIT_CRITICAL();
#ifdef IHU_STM32
    uint32_t reset_reason=ihu_reset_reason();
#else
    uint32_t reset_reason=watchdog_hw->scratch[0];
#endif
    ihu_printf(true,"RTOS kernel=%s cores=1 preemptive=1 tick_hz=%u can_rx_drops=%" PRIu32 " reply_drops=%" PRIu32 " log_drops=%" PRIu32 " record_overflows=%" PRIu32 " can_rx_high=%" PRIu32 " command_high=%" PRIu32 " reset_reason=%08" PRIx32 "\n",
        tskKERNEL_VERSION_NUMBER,(unsigned)configTICK_RATE_HZ,dropped_rx,dropped_reply,dropped_log,overflows,high_rx,high_command,reset_reason);
    static const char *const names[]={"supervisor","can_service","command_mode","sensors","schedule","usb_console"};
    for(unsigned i=0;i<IHU_TASKS;i++)ihu_printf(true,"RTOS_TASK name=%s stack_free_words=%u\n",names[i],(unsigned)uxTaskGetStackHighWaterMark(handles[i]));
}
static void publish_can(mcp_state *state){
    can_snapshot next={.state=*state};
    for(unsigned i=0;i<sizeof(observed_registers);i++)next.registers[i]=mcp_register(observed_registers[i]);
    taskENTER_CRITICAL();snapshot=next;taskEXIT_CRITICAL();
}
static void can_task(void *arg){
    (void)arg;mcp_state state;mcp_init(&state);
    if(state.ready)(void)mcp_mode(&state,0); /* Bounded startup only. */
    publish_can(&state);taskENTER_CRITICAL();can_ready=true;taskEXIT_CRITICAL();
    bool changing=false;uint8_t wanted=0;uint32_t started=0;
    for(;;){
        uint32_t now=milliseconds();cf_frame frame;can_call call;bool complete=false,ok=false;
        mcp_poll_tx(&state,now);
        for(unsigned i=0;i<16;i++){
            if(!mcp_receive(&state,&frame))break;
            if(xQueueSend(can_frames,&frame,0)!=pdPASS)increment(&can_drops);
            unsigned used=uxQueueMessagesWaiting(can_frames);
            taskENTER_CRITICAL();if(used>can_high)can_high=used;taskEXIT_CRITICAL();
            wake_app();
        }
        if(changing){
            if((mcp_register(0x0e)&0xe0)==wanted){complete=true;ok=true;changing=false;}
            else if((uint32_t)(now-started)>=100){state.ready=false;complete=true;changing=false;}
        } else if(xQueueReceive(can_calls,&call,0)==pdPASS){
            if(call.mode){
                wanted=call.wanted;changing=mcp_mode_begin(&state,wanted);started=now;
                if(!changing)complete=true;
            } else {ok=mcp_send(&state,&call.frame);complete=true;}
        }
        publish_can(&state);
        if(complete){can_reply reply={.ok=ok,.state=state};configASSERT(xQueueSend(can_replies,&reply,0)==pdPASS);}
        checkin(IHU_CAN);vTaskDelay(pdMS_TO_TICKS(1));
    }
}
static void sensor_publish(ihu_sensor_result *result){
    result->sampled=milliseconds();
    configASSERT(xQueueSend(sensor_results,result,0)==pdPASS);
    wake_app();
}

static void sensor_poll_eps(bool between_gps_chunks,bool force_adc){
    ihu_sensor_result result={.health=true,.between_gps_chunks=between_gps_chunks};
    result.eps_error=eps_read(&result.raw,&result.failed);
    result.ok=result.eps_error==EPS_OK;
    if(result.ok && eps_adc_forced(result.raw.config_bits)!=force_adc)
        result.adc_override_failed=!eps_force_adc(force_adc,&result.before,&result.after);
    sensor_publish(&result);
}

/* Read a fresh GGA after draining the receiver's queued NMEA output. */
static gps_result sensor_read_gps(void){
    const uint32_t started=milliseconds();
    gps_reader reader={0};
    gps_result result={.status=GPS_NO_DATA};
    bool fresh=false;
    while(milliseconds()-started<2500){
        sensor_call call;
        if(xQueuePeek(sensor_calls,&call,0)==pdPASS && call.op==IHU_SENSOR_POLL_EPS){
            (void)xQueueReceive(sensor_calls,&call,0);
            sensor_poll_eps(true,call.enable);
            checkin(IHU_SENSOR);
            if(milliseconds()-started>=2500)break;
        }
        uint8_t chunk[32];
#ifdef IHU_STM32
        if(!ihu_i2c_receive(0x10,chunk,sizeof(chunk)))
#else
        if(i2c_read_timeout_us(i2c1,0x10,chunk,sizeof(chunk),false,10000)!=(int)sizeof(chunk))
#endif
            return (gps_result){.status=GPS_BUS_ERROR};
        bool idle=true;
        for(unsigned i=0;i<sizeof(chunk);++i){
            if(chunk[i]!='\n')idle=false;
            if(fresh && gps_feed(&reader,chunk[i],&result))return result;
        }
        checkin(IHU_SENSOR);
        if(idle){fresh=true;vTaskDelay(pdMS_TO_TICKS(20));}
    }
    return result;
}

static void sensor_task(void *arg){
    (void)arg;eps_bus_init();taskENTER_CRITICAL();sensor_ready=true;taskEXIT_CRITICAL();
    for(;;){
        sensor_call call;
        if(xQueueReceive(sensor_calls,&call,pdMS_TO_TICKS(100))==pdPASS){
            if(call.op==IHU_SENSOR_POLL_EPS)sensor_poll_eps(false,call.enable);
            else {
                ihu_sensor_result r={.enable=call.enable};
                if(call.op==IHU_SENSOR_READ_GPS)r.gps=sensor_read_gps();
                else if(call.op==IHU_SENSOR_SET_ADC)r.ok=eps_force_adc(call.enable,&r.before,&r.after);
                else {
                    r.eps_error=eps_read(&r.raw,&r.failed);
                    r.ok=r.eps_error==EPS_OK;
                }
                sensor_publish(&r);
            }
        }
        checkin(IHU_SENSOR);
    }
}
static void run_urgent(uint32_t *cancel_before){
    ihu_controls copy;taskENTER_CRITICAL();copy=controls;controls.pending=0;taskEXIT_CRITICAL();
    static const char *const lines[]={"output cli_debug off","output cli_telem off","output umb_debug off","output umb_telem off","output uhf_telem off","output lte_telem off","uhf stop","mode safe"};
    for(unsigned i=0;i<sizeof(lines)/sizeof(lines[0]);i++)if(copy.pending&(1u<<i)){
        urgent_reply=true;ihu_app_command(lines[i]);urgent_reply=false;if(copy.sequence[i]>*cancel_before)*cancel_before=copy.sequence[i];
    }
}
static void application_task(void *arg){
    (void)arg;uint32_t began=milliseconds();
    for(;;){
        bool ready;taskENTER_CRITICAL();ready=can_ready&&sensor_ready;taskEXIT_CRITICAL();
        if(ready)break;
        if((uint32_t)(milliseconds()-began)>1000)ihu_runtime_panic(5);
        checkin(IHU_APP);vTaskDelay(pdMS_TO_TICKS(1));
    }
    ihu_app_init();taskENTER_CRITICAL();app_ready=true;taskEXIT_CRITICAL();
    uint32_t cancel_before=0;
    for(;;){
        run_urgent(&cancel_before);
        ihu_command command;
        /* Maximum normal response is the 17-record fault dump. Keep 32 slots
         * free before starting a command, leaving room for correlated results. */
        if(uxQueueSpacesAvailable(replies)>=32 && xQueueReceive(commands,&command,0)==pdPASS){
            if(command.sequence<cancel_before)usb_error("CANCELLED_BY_STOP");
            else ihu_app_command(command.line);
        }
        /* OFF is processed before collecting EPS results or advancing TX. */
        run_urgent(&cancel_before);
        bool due;taskENTER_CRITICAL();due=schedule_due;schedule_due=false;taskEXIT_CRITICAL();
        ihu_app_step(due);
        checkin(IHU_APP);
        if(uxQueueMessagesWaiting(commands)==0)(void)ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(2));
        else vTaskDelay(pdMS_TO_TICKS(1));
    }
}
static void schedule_task(void *arg){
    (void)arg;TickType_t next=xTaskGetTickCount();
    for(;;){taskENTER_CRITICAL();schedule_due=true;taskEXIT_CRITICAL();wake_app();checkin(IHU_SCHEDULE);vTaskDelayUntil(&next,pdMS_TO_TICKS(2));}
}
static void submit_command(ihu_command *command){
    taskENTER_CRITICAL();bool numbered=ihu_number_command(&controls,command);taskEXIT_CRITICAL();
    if(!numbered){usb_error("COMMAND_SEQUENCE_EXHAUSTED");wake_app();return;}
    if(ihu_urgent_index(command->line)<0 && xQueueSend(commands,command,0)!=pdPASS)usb_error("COMMAND_QUEUE_FULL");
    unsigned used=uxQueueMessagesWaiting(commands);
    taskENTER_CRITICAL();if(used>command_high)command_high=used;taskEXIT_CRITICAL();wake_app();
}
static void usb_task(void *arg){
    (void)arg;ihu_command command={0};size_t used=0;bool discard=false;
    usb_record outgoing={0};size_t sent=0;
    for(;;){
        for(unsigned i=0;i<40;i++){
#ifdef IHU_STM32
            int ch=ihu_console_read();
            if(ch<0)break;
#else
            int ch=getchar_timeout_us(0);if(ch==PICO_ERROR_TIMEOUT)break;
#endif
            if(ch=='\r'||ch=='\n'){
                if(discard)usb_error("COMMAND_TOO_LONG");
                else if(used){command.line[used]=0;submit_command(&command);}
                used=0;discard=false;
            } else if(!discard){if(ch && used+1<sizeof(command.line))command.line[used++]=(char)ch;else discard=true;}
        }
        if(!outgoing.size){
            if(xQueueReceive(control_replies,&outgoing,0)!=pdPASS &&
               xQueueReceive(replies,&outgoing,0)!=pdPASS)(void)xQueueReceive(logs,&outgoing,0);
            /* Queued records end in LF and reserve a byte for NUL. Use that
             * byte for CRLF on USB, including logs and queue errors. */
            if(outgoing.size && outgoing.text[outgoing.size-1]=='\n'){
                outgoing.text[outgoing.size-1]='\r';
                outgoing.text[outgoing.size++]='\n';
            }
            sent=0;
        }
        if(outgoing.size){
            /* SDK stdio has a bounded timeout; one small chunk per wake limits
             * USB load. A complete record is never interleaved with another. */
            if(!ihu_console_connected()){outgoing.size=0;}
            else {
                unsigned count=outgoing.size-sent;if(count>64)count=64;
#ifdef IHU_STM32
                sent+=ihu_console_write(outgoing.text+sent,count);
#else
                for(unsigned i=0;i<count;i++)putchar_raw(outgoing.text[sent++]);
#endif
                if(sent==outgoing.size)outgoing.size=0;
            }
        }
        checkin(IHU_USB);vTaskDelay(pdMS_TO_TICKS(1));
    }
}
static void supervisor_task(void *arg){
    (void)arg;uint32_t began=milliseconds();bool led=false;
#ifndef IHU_STM32
    gpio_init(13);gpio_set_dir(13,GPIO_OUT);
#endif
    for(;;){
        uint32_t now=milliseconds(),seen[IHU_TASKS],idle;bool ready;
        checkin(IHU_SUPERVISOR);
        taskENTER_CRITICAL();memcpy(seen,progress,sizeof(seen));idle=idle_progress;ready=app_ready;taskEXIT_CRITICAL();
        bool healthy=ihu_progress_ok(now,seen,IHU_TASKS,2000) && (uint32_t)(now-idle)<=2000;
        if((uint32_t)(now-began)>=1500 && !(ready && healthy))ihu_runtime_panic(6);
        led=!led;
#ifdef IHU_STM32
        ihu_watchdog_feed();
        ihu_board_led(led);
#else
        watchdog_update();
        gpio_put(13,led);
#endif
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
void ihu_runtime_start(void){
#ifdef IHU_STM32
    ihu_board_init();
#else
    stdio_init_all();
#endif
    STATIC_QUEUE(can_calls,1,can_call);STATIC_QUEUE(can_replies,1,can_reply);
    STATIC_QUEUE(can_frames,IHU_CAN_RX_QUEUE,cf_frame);
    STATIC_QUEUE(sensor_calls,1,sensor_call);STATIC_QUEUE(sensor_results,2,ihu_sensor_result);
    STATIC_QUEUE(commands,IHU_COMMAND_QUEUE,ihu_command);
    STATIC_QUEUE(replies,IHU_REPLY_QUEUE,usb_record);STATIC_QUEUE(control_replies,IHU_CONTROL_REPLY_QUEUE,usb_record);
    STATIC_QUEUE(logs,IHU_LOG_QUEUE,usb_record);
    handles[IHU_SUPERVISOR]=xTaskCreateStatic(supervisor_task,"supervisor",512,NULL,5,supervisor_stack,&task_control[IHU_SUPERVISOR]);
    handles[IHU_CAN]=xTaskCreateStatic(can_task,"can_service",1024,NULL,4,can_stack,&task_control[IHU_CAN]);
    handles[IHU_APP]=xTaskCreateStatic(application_task,"command_mode",2048,NULL,3,app_stack,&task_control[IHU_APP]);
    handles[IHU_SENSOR]=xTaskCreateStatic(sensor_task,"sensors",512,NULL,2,sensor_stack,&task_control[IHU_SENSOR]);
    handles[IHU_SCHEDULE]=xTaskCreateStatic(schedule_task,"schedule",256,NULL,2,schedule_stack,&task_control[IHU_SCHEDULE]);
    handles[IHU_USB]=xTaskCreateStatic(usb_task,"usb_console",1024,NULL,2,usb_stack,&task_control[IHU_USB]);
    app_handle=handles[IHU_APP];
    for(unsigned i=0;i<IHU_TASKS;i++)configASSERT(handles[i]);
#ifdef IHU_STM32
    ihu_watchdog_start();
#else
    watchdog_enable(4000,true);
#endif
    vTaskStartScheduler();ihu_runtime_panic(7);
}
