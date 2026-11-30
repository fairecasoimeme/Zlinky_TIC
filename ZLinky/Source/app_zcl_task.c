/*****************************************************************************
 *
* MODULE:              JN-AN-1243
 *
 * COMPONENT:          app_zcl_task.c
 *
 * DESCRIPTION:       Base Device application - ZCL Interface
 *
 ****************************************************************************
 *
 * This software is owned by NXP B.V. and/or its supplier and is protected
 * under applicable copyright laws. All rights are reserved. We grant You,
 * and any third parties, a license to use this software solely and
 * exclusively on NXP products [NXP Microcontrollers such as JN5168, JN5169,
 * JN5179, JN5189].
 * You, and any third parties must reproduce the copyright and warranty notice
 * and any other legend of ownership on each copy or partial copy of the
 * software.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 *
 * Copyright NXP B.V. 2016-2018. All rights reserved
 *
 ***************************************************************************/

/****************************************************************************/
/***        Include files                                                 ***/
/****************************************************************************/

#include <jendefs.h>
#include <AppApi.h>
#include "pdum_apl.h"
#include "pdum_gen.h"
#include "PDM.h"
#include "dbg.h"
#include "zps_gen.h"
#include "PDM_IDs.h"
#include "ZTimer.h"
#include "zcl.h"
#include "app.h"
#include "zcl_options.h"
#include "app_blink_led.h"
#include "app_zcl_task.h"
#include "app_router_node.h"
#include "app_common.h"
#include "app_main.h"

#include "base_device.h"
#include "App_Linky.h"
#include "MicroSpecific.h"
#include "app_events.h"
#ifdef CLD_GREENPOWER
#include "GreenPower.h"
#include "app_green_power.h"
#endif
#include <string.h>
#include "app_reporting.h"
#ifdef CLD_OTA
    #include "app_ota_client.h"
#endif

extern PUBLIC tsLinkyParams sLinkyParams;

/****************************************************************************/
/***        Macro Definitions                                             ***/
/****************************************************************************/
#ifdef DEBUG_ZCL
#define TRACE_ZCL   TRUE
#else
#define TRACE_ZCL   FALSE
#endif



#define ZCL_TICK_TIME        ZTIMER_TIME_MSEC(100)
#define RADIO_TEMP_UPDATE_MS 300000

/* Firmware version: single source is VERSION in ZLinky/Build/mcux/Makefile.
 * It is also pasted into 4-character strings, so it must have two digits. */
#ifndef ZLINKY_FW_VERSION
#error "ZLINKY_FW_VERSION must be defined by the Makefile"
#endif
#if (ZLINKY_FW_VERSION < 10) || (ZLINKY_FW_VERSION > 99)
#error "ZLINKY_FW_VERSION must have two digits"
#endif
#define FW_VERSION_STR_(x)   #x
#define FW_VERSION_STR(x)    FW_VERSION_STR_(x)
#define FW_VERSION_TEXT      FW_VERSION_STR(ZLINKY_FW_VERSION)

/****************************************************************************/
/***        Type Definitions                                              ***/
/****************************************************************************/

/****************************************************************************/
/***        Local Function Prototypes                                     ***/
/****************************************************************************/
PRIVATE void APP_ZCL_cbGeneralCallback(tsZCL_CallBackEvent *psEvent);
PRIVATE void APP_ZCL_cbEndpointCallback(tsZCL_CallBackEvent *psEvent);
PUBLIC  void APP_vHandleIdentify(uint16 u16Time);
PRIVATE void APP_vHandleClusterCustomCommands(tsZCL_CallBackEvent *psEvent);
PRIVATE void APP_vHandleClusterUpdate(tsZCL_CallBackEvent *psEvent);
#ifdef CLD_GREENPOWER
PRIVATE void vGPClock10ms(void);
#endif
/****************************************************************************/
/***        Exported Variables                                            ***/
/****************************************************************************/
//tsZLO_LinkyDevice sBaseDevice;
tsZHA_BaseDevice sBaseDevice;

/****************************************************************************/
/***        Local Variables                                               ***/
/****************************************************************************/
PRIVATE uint8 u8IdentifyCount = 0;
PRIVATE bool_t bIdentifyState = FALSE;

/****************************************************************************
 *
 * NAME: APP_ZCL_vInitialise
 *
 * DESCRIPTION:
 * Initialises ZCL related functions
 *
 * RETURNS:
 * void
 *
 ****************************************************************************/
PUBLIC void APP_ZCL_vInitialise(void)
{
    teZCL_Status eZCL_Status;

    /* Initialise ZLL */
    eZCL_Status = eZCL_Initialise(&APP_ZCL_cbGeneralCallback, apduZCL);
    if (eZCL_Status != E_ZCL_SUCCESS)
    {
        DBG_vPrintf(TRACE_ZCL, "\r\nErr: eZLO_Initialise:%d", eZCL_Status);
    }

    /* Start the tick timer */
    if(ZTIMER_eStart(u8TimerZCL, ZCL_TICK_TIME) != E_ZTIMER_OK)
    {
        DBG_vPrintf(TRACE_ZCL, "APP: Failed to Start Tick Timer\r\n");
    }


    /*eZCL_Status =  eZLO_RegisterSimpleMeteringEndPoint(ZLINKY_APPLICATION_ENDPOINT,
                                                   &APP_ZCL_cbEndpointCallback,
                                                   &sBaseDevice);*/
    eZCL_Status =  eZHA_RegisterBaseDeviceEndPoint(ZLINKY_APPLICATION_ENDPOINT,
                                                       &APP_ZCL_cbEndpointCallback,
                                                       &sBaseDevice);
    if (eZCL_Status != E_ZCL_SUCCESS)
    {
            DBG_vPrintf(TRACE_ZCL, "Error: eZHA_RegisterBaseDeviceEndPoint: %02x\r\r\n", eZCL_Status);
    }

    APP_vZCL_DeviceSpecific_Init();
    //vAPP_ZCL_DeviceSpecific_Init();

#ifdef CLD_OTA
    vAppInitOTA();
#endif

    //APP_vSetLed(LED1, sBaseDevice.sOnOffServerCluster.bOnOff);

    #ifdef CLD_GREENPOWER
    vApp_GP_RegisterDevice(&APP_ZCL_cbEndpointCallback);
    ZTIMER_eStart(u8GPTimerTick, GP_ZCL_TICK_TIME);
    #endif
}


/****************************************************************************
 *
 * NAME: APP_ZCL_vSetIdentifyTime
 *
 * DESCRIPTION:
 * Sets the remaining time in the identify cluster
 *
 * RETURNS:
 * void
 *
 ****************************************************************************/
PUBLIC void APP_ZCL_vSetIdentifyTime(uint16 u16Time)
{
    sBaseDevice.sIdentifyServerCluster.u16IdentifyTime = u16Time;
}

PUBLIC void APP_cbTimerLinky(void *pvParam)
{

	APP_tsEvent sAppEvent;

	sAppEvent.eType = APP_E_EVENT_PERIODIC_REPORT;
	if(ZQ_bQueueSend(&APP_msgAppEvents, &sAppEvent) == FALSE)
	{
		DBG_vPrintf(TRACE_ZCL, "\r\EVENT PERIODIC SEND ERROR : %d", sAppEvent.eType);
	}
}


/****************************************************************************
 *
 * NAME: APP_cbTimerZclTick
 *
 * DESCRIPTION:
 * Task kicked by the tick timer
 *
 * RETURNS:
 * void
 *
 ****************************************************************************/
PUBLIC void APP_cbTimerZclTick(void *pvParam)
{
    static uint32 u32Tick10ms = 9;
    static uint32 u32Tick1Sec = 99;
    static uint32 u32RadioTempUpdateMs = 0;

    tsZCL_CallBackEvent sCallBackEvent;

    if(ZTIMER_eStart(u8TimerZCL, ZTIMER_TIME_MSEC(10)) != E_ZTIMER_OK)
    {
        DBG_vPrintf(TRACE_ZCL, "APP: Failed to Start Tick Timer\r\n");
    }

    u32Tick10ms++;
    u32Tick1Sec++;
    u32RadioTempUpdateMs += 10; /* 10ms for normal timer use */

#ifdef CLD_GREENPOWER
    /* u8GPTimerTick has no slot in asTimers so it never runs: clock the Green
     * Power proxy from this tick instead of adding a 1ms wake up (issue 413) */
    vGPClock10ms();
#endif

    /* Wrap the Tick10ms counter and provide 100ms ticks to cluster */
    if (u32Tick10ms > 9)
    {
        eZCL_Update100mS();
        u32Tick10ms = 0;
    }

#ifdef CLD_OTA
    if (u32Tick1Sec == 82)   /* offset this from the 1 second roll over */
    {
        vRunAppOTAStateMachine(1000);
    }
#endif

    /* Wrap the 1 second  counter and provide 1Hz ticks to cluster */
    if(u32Tick1Sec > 99)
    {
        u32Tick1Sec = 0;
        sCallBackEvent.pZPSevent = NULL;
        sCallBackEvent.eEventType = E_ZCL_CBET_TIMER;
        vZCL_EventHandler(&sCallBackEvent);
    }
    /* Need to update radio temp ? */
    if(u32RadioTempUpdateMs >= RADIO_TEMP_UPDATE_MS)
    {
        /* Reset timer counter */
        u32RadioTempUpdateMs = 0;
        /* Update radio temperature (not loading calibration) */
        APP_vRadioTempUpdate(FALSE);
    }

    PDM_vIdleTask(10);
}

#ifdef CLD_GREENPOWER
/****************************************************************************
 *
 * NAME: vGPClock10ms
 *
 * DESCRIPTION:
 * Provides the Green Power cluster with its 1ms and 20ms time base,
 * must be called every 10ms
 *
 * RETURNS:
 * void
 *
 ****************************************************************************/
PRIVATE void vGPClock10ms(void)
{
    static bool_t bTick20ms = FALSE;
    uint8 i;

    for(i = 0; i < 10; i++)
    {
        eGP_Update1mS(GREENPOWER_END_POINT_ID);
    }

    if(bTick20ms)
    {
        eGP_Update20mS(GREENPOWER_END_POINT_ID);
    }
    bTick20ms = !bTick20ms;
}

PUBLIC void APP_cbTimerGPZclTick(void *pvParam)
{
    ZTIMER_eStart(u8GPTimerTick, GP_ZCL_TICK_TIME);
    u8GPZCLTimerEvent = E_ZCL_TIMER_CLICK_MS;
    ZQ_bQueueSend(&APP_msgGPZCLTimerEvents, &u8GPZCLTimerEvent);
}
#endif
/****************************************************************************
 *
 * NAME: APP_ZCL_vEventHandler
 *
 * DESCRIPTION:
 * Main ZCL processing task
 *
 * RETURNS:
 * void
 *
 ****************************************************************************/
PUBLIC void APP_ZCL_vEventHandler(ZPS_tsAfEvent *psStackEvent)
{
    tsZCL_CallBackEvent sCallBackEvent;
    sCallBackEvent.pZPSevent = psStackEvent;

    DBG_vPrintf(TRACE_ZCL, "ZCL_Task endpoint event:%d \r\n", psStackEvent->eType);
    sCallBackEvent.eEventType = E_ZCL_CBET_ZIGBEE_EVENT;
    vZCL_EventHandler(&sCallBackEvent);

}

/****************************************************************************/
/***        Local Functions                                               ***/
/****************************************************************************/
/****************************************************************************
 *
 * NAME: APP_ZCL_cbGeneralCallback
 *
 * DESCRIPTION:
 * General callback for ZCL events
 *
 * RETURNS:
 * void
 *
 ****************************************************************************/
PRIVATE void APP_ZCL_cbGeneralCallback(tsZCL_CallBackEvent *psEvent)
{
    switch (psEvent->eEventType)
    {

    case E_ZCL_CBET_LOCK_MUTEX:
        DBG_vPrintf(TRACE_ZCL, "\r\nEVT: Lock Mutex\r\r\n");
        break;

    case E_ZCL_CBET_UNLOCK_MUTEX:
        DBG_vPrintf(TRACE_ZCL, "\r\nEVT: Unlock Mutex\r\r\n");
        break;

    case E_ZCL_CBET_UNHANDLED_EVENT:
        DBG_vPrintf(TRACE_ZCL, "\r\nEVT: Unhandled Event\r\r\n");
        break;

    case E_ZCL_CBET_READ_ATTRIBUTES_RESPONSE:
        DBG_vPrintf(TRACE_ZCL, "\r\nEVT: Read attributes response");
        break;

    case E_ZCL_CBET_READ_REQUEST:
        DBG_vPrintf(TRACE_ZCL, "\r\nEVT: Read request");
        break;

    case E_ZCL_CBET_DEFAULT_RESPONSE:
        DBG_vPrintf(TRACE_ZCL, "\r\nEVT: Default response");
        break;

    case E_ZCL_CBET_ERROR:
        DBG_vPrintf(TRACE_ZCL, "\r\nEVT: Error : %d", psEvent->eZCL_Status);
        break;

    case E_ZCL_CBET_TIMER:
        DBG_vPrintf(TRACE_ZCL, "\r\nEVT: Timer");
        break;

    case E_ZCL_CBET_ZIGBEE_EVENT:
        DBG_vPrintf(TRACE_ZCL, "\r\nEVT: ZigBee");
        break;

    case E_ZCL_CBET_CLUSTER_CUSTOM:
        DBG_vPrintf(TRACE_ZCL, "\r\nEP EVT: Custom");
        break;

    default:
        DBG_vPrintf(TRACE_ZCL, "\r\nInvalid event type");
        break;

    }

}


/****************************************************************************
 *
 * NAME: APP_ZCL_cbEndpointCallback
 *
 * DESCRIPTION:
 * Endpoint specific callback for ZCL events
 *
 * RETURNS:
 * void
 *
 ****************************************************************************/
PRIVATE void APP_ZCL_cbEndpointCallback(tsZCL_CallBackEvent *psEvent)
{

    switch (psEvent->eEventType)
    {
        case E_ZCL_CBET_LOCK_MUTEX:
            break;

        case E_ZCL_CBET_UNLOCK_MUTEX:
            break;

        case E_ZCL_CBET_UNHANDLED_EVENT:
            DBG_vPrintf(TRACE_ZCL, "\r\nEP EVT: Unhandled event");
            break;

        case E_ZCL_CBET_READ_INDIVIDUAL_ATTRIBUTE_RESPONSE:
            DBG_vPrintf(TRACE_ZCL, "\r\nEP EVT: Rd Attr Rsp %04x AS %d", psEvent->uMessage.sIndividualAttributeResponse.u16AttributeEnum,
                psEvent->uMessage.sIndividualAttributeResponse.eAttributeStatus);
            break;

        case E_ZCL_CBET_READ_ATTRIBUTES_RESPONSE:
            DBG_vPrintf(TRACE_ZCL, "\r\nEP EVT: Read attributes response");
            break;

        case E_ZCL_CBET_READ_REQUEST:
            DBG_vPrintf(TRACE_ZCL, "\r\nEP EVT: Read request");
            break;

        case E_ZCL_CBET_DEFAULT_RESPONSE:
            DBG_vPrintf(TRACE_ZCL, "\r\nEP EVT: Default response");
            break;

        case E_ZCL_CBET_ERROR:
            DBG_vPrintf(TRACE_ZCL, "\r\nEP EVT: Error");
            break;

        case E_ZCL_CBET_TIMER:
            DBG_vPrintf(TRACE_ZCL, "\r\nEP EVT: Timer");
            break;

        case E_ZCL_CBET_ZIGBEE_EVENT:
            DBG_vPrintf(TRACE_ZCL, "\r\nEP EVT: ZigBee");

            break;

        case E_ZCL_CBET_CLUSTER_CUSTOM:
            DBG_vPrintf(TRACE_ZCL, "\r\nEP EVT: Custom Cl %04x\r\n", psEvent->uMessage.sClusterCustomMessage.u16ClusterId);
            GPIO_PinWrite(GPIO, 0, 10, 1);
            APP_vHandleClusterCustomCommands(psEvent);

        break;

        case E_ZCL_CBET_WRITE_INDIVIDUAL_ATTRIBUTE:
            DBG_vPrintf(TRACE_ZCL, "\r\nEP EVT: Write Individual Attribute Status %02x\r\n", psEvent->eZCL_Status);
            if ((LIXEE_CLUSTER_ID_LINKY == psEvent->psClusterInstance->psClusterDefinition->u16ClusterEnum) &&
                (psEvent->uMessage.sIndividualAttributeResponse.u16AttributeEnum == E_CLD_LINKY_PERIODIC_SEND) &&
                (psEvent->uMessage.sIndividualAttributeResponse.eAttributeStatus == E_ZCL_CMDS_SUCCESS))
            {
                SaveLinkyPeriod();
            }
        break;

        case E_ZCL_CBET_REPORT_INDIVIDUAL_ATTRIBUTE:
        {
            tsZCL_IndividualAttributesResponse    *psIndividualAttributeResponse = &psEvent->uMessage.sIndividualAttributeResponse;
            DBG_vPrintf(TRACE_ZCL,"Individual Report attribute for Cluster = %d\r\n", psEvent->psClusterInstance->psClusterDefinition->u16ClusterEnum);
            DBG_vPrintf(TRACE_ZCL,"eAttributeDataType = %d\r\n", psIndividualAttributeResponse->eAttributeDataType);
            DBG_vPrintf(TRACE_ZCL,"u16AttributeEnum = %d\r\n", psIndividualAttributeResponse->u16AttributeEnum );
            DBG_vPrintf(TRACE_ZCL,"eAttributeStatus = %d\r\n", psIndividualAttributeResponse->eAttributeStatus );
        }
            break;

        case E_ZCL_CBET_REPORT_INDIVIDUAL_ATTRIBUTES_CONFIGURE:
        {
            tsZCL_AttributeReportingConfigurationRecord    *psAttributeReportingRecord = &psEvent->uMessage.sAttributeReportingConfigurationRecord;
            DBG_vPrintf(TRACE_ZCL,"Individual Configure Report Cluster %d Attrib %d Type %d Min %d Max %d IntV %d Direcct %d Change %d\r\n",
                    psEvent->psClusterInstance->psClusterDefinition->u16ClusterEnum,
                    psAttributeReportingRecord->u16AttributeEnum,
                    psAttributeReportingRecord->eAttributeDataType,
                    psAttributeReportingRecord->u16MinimumReportingInterval,
                    psAttributeReportingRecord->u16MaximumReportingInterval,
                    psAttributeReportingRecord->u16TimeoutPeriodField,
                    psAttributeReportingRecord->u8DirectionIsReceived,
                    psAttributeReportingRecord->uAttributeReportableChange);
            DBG_vPrintf(TRACE_ZCL,"psEvent->eZCL_Status = %d\r\n", psEvent->eZCL_Status );
            if(SE_CLUSTER_ID_SIMPLE_METERING == psEvent->psClusterInstance->psClusterDefinition->u16ClusterEnum)
			{
            	if (E_ZCL_SUCCESS == psEvent->eZCL_Status)
            	{
            		vSaveReportableRecord(SE_CLUSTER_ID_SIMPLE_METERING,psAttributeReportingRecord);
            	}

				if(E_ZCL_RESTORE_DEFAULT_REPORT_CONFIGURATION == psEvent->eZCL_Status)
				{

					vRestoreDefaultRecord(app_u8GetDeviceEndpoint(),
										SE_CLUSTER_ID_SIMPLE_METERING,
										  psAttributeReportingRecord);
				}
			}else if(MEASUREMENT_AND_SENSING_CLUSTER_ID_ELECTRICAL_MEASUREMENT == psEvent->psClusterInstance->psClusterDefinition->u16ClusterEnum)
			{
				DBG_vPrintf(TRACE_ZCL,"\r\npsEvent->eZCL_Status = %d",psEvent->eZCL_Status);
				if (E_ZCL_SUCCESS == psEvent->eZCL_Status)
				{

					vSaveReportableRecord(MEASUREMENT_AND_SENSING_CLUSTER_ID_ELECTRICAL_MEASUREMENT,psAttributeReportingRecord);
				}


			}else if(LIXEE_CLUSTER_ID_LINKY == psEvent->psClusterInstance->psClusterDefinition->u16ClusterEnum)
			{
				DBG_vPrintf(TRACE_ZCL,"\r\npsEvent->eZCL_Status = %d",psEvent->eZCL_Status);
				if (E_ZCL_SUCCESS == psEvent->eZCL_Status)
				{

					vSaveReportableRecord(LIXEE_CLUSTER_ID_LINKY,psAttributeReportingRecord);
				}

			}
        }
        break;

        case E_ZCL_CBET_CLUSTER_UPDATE:
            DBG_vPrintf(TRACE_ZCL, "Update Id %04x\r\n", psEvent->psClusterInstance->psClusterDefinition->u16ClusterEnum);
            //APP_vHandleClusterUpdate(psEvent);
            break;
        case E_ZCL_CBET_REPORT_REQUEST:
            break;

        case E_ZCL_CBET_WRITE_ATTRIBUTES:
        	if(psEvent->psClusterInstance->psClusterDefinition->u16ClusterEnum == GENERAL_CLUSTER_ID_BASIC)
			{
				DBG_vPrintf(TRACE_ZCL, "\r\n-----------------TUYA ------ EP EVT: E_ZCL_CBET_WRITE_ATTRIBUTES type 0x%x", (uint8)psEvent->eEventType);
				SaveLinkyParams();


			}

            break;

        default:
            DBG_vPrintf(TRACE_ZCL, "\r\nEP EVT: Invalid evt type 0x%x", (uint8)psEvent->eEventType);
            break;
    }

}

/****************************************************************************
 *
 * NAME: APP_vHandleIdentify
 *
 * DESCRIPTION:
 * Application identify handler
 *
 * PARAMETER: void
 *
 * RETURNS: void
 *
 ****************************************************************************/
PUBLIC void APP_vHandleIdentify(uint16 u16Time)
{
    static bool bActive = FALSE;
    if (u16Time == 0)
    {
            /*
             * Restore to off/off state
             */
    	//vStartAwakeTimer(5);
    	//vStartBlinkTimer(50);
        bActive = FALSE;
    }
    else
    {
        /* Set the Identify levels */
        if (!bActive) {
            bActive = TRUE;
            u8IdentifyCount = 5;
            bIdentifyState = TRUE;
            //vStartAwakeTimer(u8IdentifyCount);
            //vStartBlinkTimer(50);
        }
    }
}

#ifdef CLD_IDENTIFY_10HZ_TICK
/****************************************************************************
 *
 * NAME: vIdEffectTick
 *
 * DESCRIPTION:
 * ZLO Device Specific identify tick
 *
 * PARAMETER: void
 *
 * RETURNS: void
 *
 ****************************************************************************/
PUBLIC void vIdEffectTick(uint8 u8Endpoint)
{

    if ((u8Endpoint == ZLINKY_APPLICATION_ENDPOINT) &&
        (sBaseDevice.sIdentifyServerCluster.u16IdentifyTime > 0 ))
    {
        u8IdentifyCount--;
        if (u8IdentifyCount == 0)
        {
            u8IdentifyCount = 5;
            bIdentifyState = (bIdentifyState)? FALSE: TRUE;
            //APP_vSetLed(LED1, bIdentifyState);
        }
    }
}
#endif

/****************************************************************************
 *
 * NAME: APP_vHandleClusterCustomCommands
 *
 * DESCRIPTION:
 * callback for ZCL cluster custom command events
 *
 * RETURNS:
 * void
 *
 ****************************************************************************/
PRIVATE void APP_vHandleClusterCustomCommands(tsZCL_CallBackEvent *psEvent)
{
      switch(psEvent->uMessage.sClusterCustomMessage.u16ClusterId)
    {
        case GENERAL_CLUSTER_ID_IDENTIFY:
        {
            tsCLD_IdentifyCallBackMessage *psCallBackMessage = (tsCLD_IdentifyCallBackMessage*)psEvent->uMessage.sClusterCustomMessage.pvCustomData;
            if (psCallBackMessage->u8CommandId == E_CLD_IDENTIFY_CMD_IDENTIFY)
            {
                APP_vHandleIdentify(sBaseDevice.sIdentifyServerCluster.u16IdentifyTime);
            }
        }
        break;

        case TUYA_SPECIFIC_ID_LINKY:
        {
        	tsCLD_TuyaSpecificCallBackMessage *psCallBackMessage = (tsCLD_TuyaSpecificCallBackMessage*)psEvent->uMessage.sClusterCustomMessage.pvCustomData;
        	DBG_vPrintf(TRACE_ZCL, "\r\n--------------------------------TUYA_SPECIFIC_ID_LINKY");
        	if (psCallBackMessage->u8CommandId == E_CLD_TUYA_MCU_VERSION_REQ )
        	{
        		DBG_vPrintf(TRACE_ZCL, "\r\n--------------------------------E_CLD_TUYA_MCU_VERSION_REQ");
        	}
        }
        break;
        case GENERAL_CLUSTER_ID_BASIC:
        {
            tsCLD_BasicCallBackMessage *psCallBackMessage = (tsCLD_BasicCallBackMessage*)psEvent->uMessage.sClusterCustomMessage.pvCustomData;
            if (psCallBackMessage->u8CommandId == E_CLD_BASIC_CMD_RESET_TO_FACTORY_DEFAULTS )
            {
                DBG_vPrintf(TRACE_ZCL, "Basic Factory Reset Received\r\n");
               // memset(&sBaseDevice,0,sizeof(tsZLO_LinkyDevice));
                memset(&sBaseDevice,0,sizeof(tsZHA_BaseDevice));
                APP_vZCL_DeviceSpecific_Init();
                #ifdef CLD_OTA
                    vAppInitOTA();
                #endif
                    /*eZLO_RegisterSimpleMeteringEndPoint(ZLINKY_APPLICATION_ENDPOINT,
                                                &APP_ZCL_cbEndpointCallback,
                                                &sBaseDevice);*/
                    eZHA_RegisterBaseDeviceEndPoint(ZLINKY_APPLICATION_ENDPOINT,
                                                                           &APP_ZCL_cbEndpointCallback,
                                                                           &sBaseDevice);

        #ifdef CLD_GREENPOWER
                vApp_GP_RegisterDevice(&APP_ZCL_cbEndpointCallback);
        #endif
            }
        }
        break;

        #ifdef CLD_OTA
            case OTA_CLUSTER_ID:
            {
                tsOTA_CallBackMessage *psCallBackMessage = (tsOTA_CallBackMessage *)psEvent->uMessage.sClusterCustomMessage.pvCustomData;
                vHandleAppOtaClient(psCallBackMessage);
            }
            break;
        #endif

        #ifdef CLD_GREENPOWER
            case GREENPOWER_CLUSTER_ID:
            {
                tsGP_GreenPowerCallBackMessage *psCallBackMessage = (tsGP_GreenPowerCallBackMessage *)psEvent->uMessage.sClusterCustomMessage.pvCustomData;
                vHandleGreenPowerEvent(psCallBackMessage);
            }
            break;
        #endif

        break;
    }
}

/****************************************************************************
 *
 * NAME: APP_vHandleClusterUpdate
 *
 * DESCRIPTION:
 * callback for ZCL cluster update events
 *
 * RETURNS:
 * void
 *
 ****************************************************************************/
PRIVATE void APP_vHandleClusterUpdate(tsZCL_CallBackEvent *psEvent)
{
    if (psEvent->psClusterInstance->psClusterDefinition->u16ClusterEnum == GENERAL_CLUSTER_ID_IDENTIFY)
    {
        APP_vHandleIdentify(sBaseDevice.sIdentifyServerCluster.u16IdentifyTime);
        if(sBaseDevice.sIdentifyServerCluster.u16IdentifyTime == 0)
        {
            tsBDB_ZCLEvent  sBDBZCLEvent;
            /* provide callback to BDB handler for identify on Target */
            sBDBZCLEvent.eType = BDB_E_ZCL_EVENT_IDENTIFY;
            sBDBZCLEvent.psCallBackEvent = psEvent;
            BDB_vZclEventHandler(&sBDBZCLEvent);
        }
    }
}

/****************************************************************************
 *
 * NAME: APP_vZCL_DeviceSpecific_Init
 *
 * DESCRIPTION:
 * ZCL specific initialization
 *
 * RETURNS:
 * void
 *
 ****************************************************************************/
PUBLIC void APP_vZCL_DeviceSpecific_Init(void)
{
	DBG_vPrintf(TRACE_ZCL, "\r\n ------ TUYA sLinkyParams.u8LinkyModeTuya : %d",sLinkyParams.u8LinkyModeTuya);
	if ((sLinkyParams.u8LinkyModeTuya == 0x0d) || (sLinkyParams.u8LinkyModeTuya == 0x13))
	{
		/* TUYA */

		memcpy(sBaseDevice.sBasicServerCluster.au8ManufacturerName, "_TZE284_dikb3dp6", CLD_BAS_MANUF_NAME_SIZE);
		sBaseDevice.sBasicServerCluster.sManufacturerName.u8Length = CLD_BAS_MANUF_NAME_SIZE  ;
		sBaseDevice.sBasicServerCluster.sManufacturerName.pu8Data = sBaseDevice.sBasicServerCluster.au8ManufacturerName;

		memcpy(sBaseDevice.sBasicServerCluster.au8ModelIdentifier, "TS0601", CLD_BAS_MODEL_ID_SIZE);
		sBaseDevice.sBasicServerCluster.sModelIdentifier.u8Length = CLD_BAS_MODEL_ID_SIZE ;
		sBaseDevice.sBasicServerCluster.sModelIdentifier.pu8Data = sBaseDevice.sBasicServerCluster.au8ModelIdentifier;
		memcpy(sBaseDevice.sBasicServerCluster.au8DateCode, "20261130", CLD_BAS_DATE_SIZE);

		memcpy(sBaseDevice.sBasicServerCluster.au8SWBuildID, "6000-10" FW_VERSION_TEXT, CLD_BAS_SW_BUILD_SIZE);

		memcpy(sBaseDevice.sBasicServerCluster.au8ProductURL, "LiXee.fr", CLD_BAS_URL_SIZE);
		memcpy(sBaseDevice.sBasicServerCluster.au8ProductCode, "00" FW_VERSION_TEXT, CLD_BAS_PCODE_SIZE);
		memcpy(sBaseDevice.sLinkyServerCluster.au8LinkyOptarif, "BASE",4);
		sBaseDevice.sBasicServerCluster.ePowerSource=1;
		sBaseDevice.sBasicServerCluster.u8ZCLVersion=3;
		sBaseDevice.sBasicServerCluster.u8ApplicationVersion=0x4a;
		sBaseDevice.sSimpleMeteringServerCluster.eMeteringDeviceType = E_CLD_SM_MDT_ELECTRIC;



	}else{
		memcpy(sBaseDevice.sBasicServerCluster.au8ManufacturerName, "LiXee", 5);
		sBaseDevice.sBasicServerCluster.sManufacturerName.u8Length = 5  ;
		sBaseDevice.sBasicServerCluster.sManufacturerName.pu8Data = sBaseDevice.sBasicServerCluster.au8ManufacturerName;

		memcpy(sBaseDevice.sBasicServerCluster.au8ModelIdentifier, "ZLinky_TIC", 10);
		sBaseDevice.sBasicServerCluster.sModelIdentifier.u8Length = 10 ;
		sBaseDevice.sBasicServerCluster.sModelIdentifier.pu8Data = sBaseDevice.sBasicServerCluster.au8ModelIdentifier;

		memcpy(sBaseDevice.sBasicServerCluster.au8DateCode, "20261130", CLD_BAS_DATE_SIZE);
		#ifdef LIMITED
			memcpy(sBaseDevice.sBasicServerCluster.au8SWBuildID, "4001-00" FW_VERSION_TEXT, CLD_BAS_SW_BUILD_SIZE);
		#else
			memcpy(sBaseDevice.sBasicServerCluster.au8SWBuildID, "4000-00" FW_VERSION_TEXT, CLD_BAS_SW_BUILD_SIZE);
		#endif

		memcpy(sBaseDevice.sBasicServerCluster.au8ProductURL, "LiXee.fr", CLD_BAS_URL_SIZE);
		memcpy(sBaseDevice.sBasicServerCluster.au8ProductCode, "00" FW_VERSION_TEXT, CLD_BAS_PCODE_SIZE);
		memcpy(sBaseDevice.sLinkyServerCluster.au8LinkyOptarif, "BASE",4);

		sBaseDevice.sBasicServerCluster.u8ApplicationVersion=ZLINKY_FW_VERSION;
		sBaseDevice.sSimpleMeteringServerCluster.eMeteringDeviceType = E_CLD_SM_MDT_ELECTRIC;

	}

	/* The running image is the same whatever the presented identity */
	sBaseDevice.sCLD_OTA.u32CurrentFileVersion = ZLINKY_FW_VERSION;

}

/****************************************************************************/
/***        END OF FILE                                                   ***/
/****************************************************************************/
