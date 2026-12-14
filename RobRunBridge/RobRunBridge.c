#include <ntddk.h>
#include <ntstrsafe.h>

#define BRIDGE_DEVICE_TYPE 0x8000U

#define IOCTL_BRIDGE_ATTACH_PROCESS CTL_CODE( \
    BRIDGE_DEVICE_TYPE, 0x801, METHOD_BUFFERED, FILE_ANY_ACCESS)

#define IOCTL_BRIDGE_GET_MODULE_BASE CTL_CODE( \
    BRIDGE_DEVICE_TYPE, 0x802, METHOD_BUFFERED, FILE_ANY_ACCESS)

#define IOCTL_BRIDGE_TRANSLATE_VA CTL_CODE( \
    BRIDGE_DEVICE_TYPE, 0x803, METHOD_BUFFERED, FILE_ANY_ACCESS)

#define IOCTL_BRIDGE_READ_PHYSICAL CTL_CODE( \
    BRIDGE_DEVICE_TYPE, 0x804, METHOD_BUFFERED, FILE_ANY_ACCESS)

#pragma pack(push, 1)
typedef struct _BRIDGE_ATTACH_REQUEST {
    UINT32 pid;
    UINT32 reserved;
    UINT64 out_cr3;
    INT32 nt_status;
} BRIDGE_ATTACH_REQUEST, * PBRIDGE_ATTACH_REQUEST;

typedef struct _BRIDGE_MODULE_REQUEST {
    UINT32 pid;
    UINT32 reserved;
    WCHAR module_name[64];
    UINT64 out_base;
    INT32 nt_status;
} BRIDGE_MODULE_REQUEST, * PBRIDGE_MODULE_REQUEST;

typedef struct _BRIDGE_TRANSLATE_REQUEST {
    UINT64 cr3;
    UINT64 virtual_address;
    UINT64 out_physical_address;
    INT32 nt_status;
} BRIDGE_TRANSLATE_REQUEST, * PBRIDGE_TRANSLATE_REQUEST;

typedef struct _BRIDGE_READ_PHYS_HEADER {
    UINT64 physical_address;
    UINT64 size;
    INT32 nt_status;
    UINT32 reserved;
} BRIDGE_READ_PHYS_HEADER, * PBRIDGE_READ_PHYS_HEADER;
#pragma pack(pop)

static const WCHAR kDeviceName[] = L"\\Device\\RobRunBridge";
static const WCHAR kSymlinkName[] = L"\\DosDevices\\RobRunBridge";

static PDEVICE_OBJECT g_DeviceObject = NULL;
static BOOLEAN g_SymlinkCreated = FALSE;

// Zwrotki systemowe do pobrania baz modulow i CR3 procesu (wymagaja pelnych naglowkow/rozwiniec).
NTKERNELAPI PVOID PsGetProcessSectionBaseAddress(PEPROCESS Process);
NTKERNELAPI NTSTATUS MmCopyVirtualMemory(
    PEPROCESS FromProcess,
    PVOID FromAddress,
    PEPROCESS ToProcess,
    PVOID ToAddress,
    SIZE_T BufferSize,
    KPROCESSOR_MODE PreviousMode,
    PSIZE_T NumberOfBytesCopied);

static NTSTATUS ReadProcessVaToBuffer(
    UINT32 pid,
    UINT64 virtual_address,
    PVOID out_buffer,
    SIZE_T size)
{
    if (pid == 0 || virtual_address == 0 || out_buffer == NULL || size == 0) {
        return STATUS_INVALID_PARAMETER;
    }

    PEPROCESS target_proc = NULL;
    NTSTATUS status = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)pid, &target_proc);
    if (!NT_SUCCESS(status)) {
        return status;
    }

    SIZE_T copied = 0;
    status = MmCopyVirtualMemory(
        target_proc,
        (PVOID)(ULONG_PTR)virtual_address,
        PsGetCurrentProcess(),
        out_buffer,
        size,
        KernelMode,
        &copied);

    ObDereferenceObject(target_proc);

    if (NT_SUCCESS(status) && copied != size) {
        return STATUS_PARTIAL_COPY;
    }
    return status;
}

static NTSTATUS BridgeDispatchCreateClose(
    PDEVICE_OBJECT DeviceObject,
    PIRP Irp)
{
    UNREFERENCED_PARAMETER(DeviceObject);
    Irp->IoStatus.Status = STATUS_SUCCESS;
    Irp->IoStatus.Information = 0;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

static NTSTATUS BridgeDispatchDeviceControl(
    PDEVICE_OBJECT DeviceObject,
    PIRP Irp)
{
    UNREFERENCED_PARAMETER(DeviceObject);

    PIO_STACK_LOCATION stack = IoGetCurrentIrpStackLocation(Irp);
    ULONG ioctl = stack->Parameters.DeviceIoControl.IoControlCode;
    ULONG in_len = stack->Parameters.DeviceIoControl.InputBufferLength;
    ULONG out_len = stack->Parameters.DeviceIoControl.OutputBufferLength;
    PVOID buf = Irp->AssociatedIrp.SystemBuffer;

    NTSTATUS status = STATUS_INVALID_DEVICE_REQUEST;
    ULONG_PTR info = 0;

    if (buf == NULL) {
        status = STATUS_INVALID_PARAMETER;
        Irp->IoStatus.Status = status;
        Irp->IoStatus.Information = 0;
        IoCompleteRequest(Irp, IO_NO_INCREMENT);
        return status;
    }

    switch (ioctl) {
    case IOCTL_BRIDGE_ATTACH_PROCESS: {
        if (in_len < sizeof(BRIDGE_ATTACH_REQUEST) || out_len < sizeof(BRIDGE_ATTACH_REQUEST)) {
            status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        PBRIDGE_ATTACH_REQUEST req = (PBRIDGE_ATTACH_REQUEST)buf;
        PEPROCESS proc = NULL;
        status = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)req->pid, &proc);
        if (NT_SUCCESS(status)) {
            ObDereferenceObject(proc);
            // W prostym sterowniku WDM mozemy tu zwrocic znacznik/CR3 po dopisaniu odczytu DirectoryTableBase z EPROCESS.
            // Na razie ustawiamy niezerowy token lub 0 gdy nie wyciagamy jeszcze CR3 z KPROCESS.
            req->out_cr3 = 0;
            req->nt_status = (INT32)STATUS_SUCCESS;
            info = sizeof(BRIDGE_ATTACH_REQUEST);
            status = STATUS_SUCCESS;
        }
        else {
            req->out_cr3 = 0;
            req->nt_status = (INT32)status;
            info = sizeof(BRIDGE_ATTACH_REQUEST);
            status = STATUS_SUCCESS;
        }
        break;
    }

    case IOCTL_BRIDGE_GET_MODULE_BASE: {
        if (in_len < sizeof(BRIDGE_MODULE_REQUEST) || out_len < sizeof(BRIDGE_MODULE_REQUEST)) {
            status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        PBRIDGE_MODULE_REQUEST req = (PBRIDGE_MODULE_REQUEST)buf;
        req->module_name[63] = L'\0';
        req->out_base = 0;
        // Wyliczanie bazy konkretnego modulu (GameAssembly.dll / UnityPlayer.dll) wymaga przejscia PEB/Ldr
        // w kontekscie procesu docelowego lub wyliczenia z user-mode.
        req->nt_status = (INT32)STATUS_NOT_IMPLEMENTED;
        info = sizeof(BRIDGE_MODULE_REQUEST);
        status = STATUS_SUCCESS;
        break;
    }

    case IOCTL_BRIDGE_TRANSLATE_VA: {
        if (in_len < sizeof(BRIDGE_TRANSLATE_REQUEST) || out_len < sizeof(BRIDGE_TRANSLATE_REQUEST)) {
            status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        PBRIDGE_TRANSLATE_REQUEST req = (PBRIDGE_TRANSLATE_REQUEST)buf;
        req->out_physical_address = 0;
        // Tlumaczenie VA -> PA przez tablice stron wymaga bezpiecznego odczytu PML4/PDPT/PD/PT z pamieci fizycznej.
        req->nt_status = (INT32)STATUS_NOT_IMPLEMENTED;
        info = sizeof(BRIDGE_TRANSLATE_REQUEST);
        status = STATUS_SUCCESS;
        break;
    }

    case IOCTL_BRIDGE_READ_PHYSICAL: {
        if (in_len < sizeof(BRIDGE_READ_PHYS_HEADER) || out_len < sizeof(BRIDGE_READ_PHYS_HEADER)) {
            status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        PBRIDGE_READ_PHYS_HEADER hdr = (PBRIDGE_READ_PHYS_HEADER)buf;
        SIZE_T req_size = (SIZE_T)hdr->size;
        if (req_size == 0 || (SIZE_T)out_len < sizeof(BRIDGE_READ_PHYS_HEADER) + req_size) {
            status = STATUS_BUFFER_TOO_SMALL;
            break;
        }

        PHYSICAL_ADDRESS pa;
        pa.QuadPart = (LONGLONG)hdr->physical_address;
        PVOID mapped = MmMapIoSpaceEx(pa, req_size, PAGE_READONLY);
        if (mapped == NULL) {
            hdr->nt_status = (INT32)STATUS_INSUFFICIENT_RESOURCES;
            info = sizeof(BRIDGE_READ_PHYS_HEADER);
            status = STATUS_SUCCESS;
            break;
        }

        RtlCopyMemory((PUCHAR)buf + sizeof(BRIDGE_READ_PHYS_HEADER), mapped, req_size);
        MmUnmapIoSpace(mapped, req_size);

        hdr->nt_status = (INT32)STATUS_SUCCESS;
        info = sizeof(BRIDGE_READ_PHYS_HEADER) + req_size;
        status = STATUS_SUCCESS;
        break;
    }

    default:
        status = STATUS_INVALID_DEVICE_REQUEST;
        break;
    }

    Irp->IoStatus.Status = status;
    Irp->IoStatus.Information = info;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return status;
}

static VOID BridgeUnload(PDRIVER_OBJECT DriverObject)
{
    UNREFERENCED_PARAMETER(DriverObject);

    UNICODE_STRING symlink_uni;
    if (g_SymlinkCreated) {
        RtlInitUnicodeString(&symlink_uni, kSymlinkName);
        IoDeleteSymbolicLink(&symlink_uni);
        g_SymlinkCreated = FALSE;
    }

    if (g_DeviceObject != NULL) {
        IoDeleteDevice(g_DeviceObject);
        g_DeviceObject = NULL;
    }
}

NTSTATUS DriverEntry(
    PDRIVER_OBJECT DriverObject,
    PUNICODE_STRING RegistryPath)
{
    UNREFERENCED_PARAMETER(RegistryPath);

    UNICODE_STRING dev_uni;
    UNICODE_STRING symlink_uni;
    RtlInitUnicodeString(&dev_uni, kDeviceName);
    RtlInitUnicodeString(&symlink_uni, kSymlinkName);

    NTSTATUS status = IoCreateDevice(
        DriverObject,
        0,
        &dev_uni,
        FILE_DEVICE_UNKNOWN,
        FILE_DEVICE_SECURE_OPEN,
        FALSE,
        &g_DeviceObject);
    if (!NT_SUCCESS(status)) {
        return status;
    }

    status = IoCreateSymbolicLink(&symlink_uni, &dev_uni);
    if (!NT_SUCCESS(status)) {
        IoDeleteDevice(g_DeviceObject);
        g_DeviceObject = NULL;
        return status;
    }

    g_SymlinkCreated = TRUE;

    DriverObject->MajorFunction[IRP_MJ_CREATE] = BridgeDispatchCreateClose;
    DriverObject->MajorFunction[IRP_MJ_CLOSE] = BridgeDispatchCreateClose;
    DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = BridgeDispatchDeviceControl;
    DriverObject->DriverUnload = BridgeUnload;

    return STATUS_SUCCESS;
}