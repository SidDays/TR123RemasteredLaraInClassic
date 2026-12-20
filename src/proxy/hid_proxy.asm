EXTERN g_hid_procs:QWORD

.code

HID_THUNK MACRO name, idx
PUBLIC Proxy_&name
Proxy_&name PROC
    jmp qword ptr [g_hid_procs + idx * 8]
Proxy_&name ENDP
ENDM

HID_THUNK HidD_FlushQueue, 0
HID_THUNK HidD_FreePreparsedData, 1
HID_THUNK HidD_GetAttributes, 2
HID_THUNK HidD_GetConfiguration, 3
HID_THUNK HidD_GetFeature, 4
HID_THUNK HidD_GetHidGuid, 5
HID_THUNK HidD_GetIndexedString, 6
HID_THUNK HidD_GetInputReport, 7
HID_THUNK HidD_GetManufacturerString, 8
HID_THUNK HidD_GetMsGenreDescriptor, 9
HID_THUNK HidD_GetNumInputBuffers, 10
HID_THUNK HidD_GetPhysicalDescriptor, 11
HID_THUNK HidD_GetPreparsedData, 12
HID_THUNK HidD_GetProductString, 13
HID_THUNK HidD_GetSerialNumberString, 14
HID_THUNK HidD_Hello, 15
HID_THUNK HidD_SetConfiguration, 16
HID_THUNK HidD_SetFeature, 17
HID_THUNK HidD_SetNumInputBuffers, 18
HID_THUNK HidD_SetOutputReport, 19
HID_THUNK HidP_GetButtonArray, 20
HID_THUNK HidP_GetButtonCaps, 21
HID_THUNK HidP_GetCaps, 22
HID_THUNK HidP_GetData, 23
HID_THUNK HidP_GetExtendedAttributes, 24
HID_THUNK HidP_GetLinkCollectionNodes, 25
HID_THUNK HidP_GetScaledUsageValue, 26
HID_THUNK HidP_GetSpecificButtonCaps, 27
HID_THUNK HidP_GetSpecificValueCaps, 28
HID_THUNK HidP_GetUsageValue, 29
HID_THUNK HidP_GetUsageValueArray, 30
HID_THUNK HidP_GetUsages, 31
HID_THUNK HidP_GetUsagesEx, 32
HID_THUNK HidP_GetValueCaps, 33
HID_THUNK HidP_GetVersionInternal, 34
HID_THUNK HidP_InitializeReportForID, 35
HID_THUNK HidP_MaxDataListLength, 36
HID_THUNK HidP_MaxUsageListLength, 37
HID_THUNK HidP_SetButtonArray, 38
HID_THUNK HidP_SetData, 39
HID_THUNK HidP_SetScaledUsageValue, 40
HID_THUNK HidP_SetUsageValue, 41
HID_THUNK HidP_SetUsageValueArray, 42
HID_THUNK HidP_SetUsages, 43
HID_THUNK HidP_TranslateUsagesToI8042ScanCodes, 44
HID_THUNK HidP_UnsetUsages, 45
HID_THUNK HidP_UsageListDifference, 46

END
