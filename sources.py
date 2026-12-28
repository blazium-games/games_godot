"""The Breakpad files that each platform needs. SConstruct builds exactly these."""

COMMON = [
    "common/convert_UTF.cc",
    "common/md5.cc",
    "common/string_conversion.cc",
    "client/minidump_file_writer.cc",
]
BREAKPAD = {
    "windows": [
        "client/windows/handler/exception_handler.cc",
        "client/windows/crash_generation/crash_generation_client.cc",
        "common/windows/guid_string.cc",
        "common/windows/string_utils.cc",
    ],
    "macos": COMMON
    + [
        "client/mac/handler/dynamic_images.cc",
        "client/mac/handler/exception_handler.cc",
        "client/mac/handler/minidump_generator.cc",
        "client/mac/crash_generation/crash_generation_client.cc",
        "common/mac/MachIPC.mm",
        "common/mac/arch_utilities.cc",
        "common/mac/bootstrap_compat.cc",
        "common/mac/file_id.cc",
        "common/mac/macho_id.cc",
        "common/mac/macho_utilities.cc",
        "common/mac/macho_walker.cc",
        "common/mac/string_utilities.cc",
    ],
    "linux": COMMON
    + [
        "client/linux/handler/exception_handler.cc",
        "client/linux/handler/minidump_descriptor.cc",
        "client/linux/minidump_writer/minidump_writer.cc",
        "client/linux/minidump_writer/linux_dumper.cc",
        "client/linux/minidump_writer/linux_ptrace_dumper.cc",
        "client/linux/dump_writer_common/thread_info.cc",
        "client/linux/dump_writer_common/ucontext_reader.cc",
        "client/linux/microdump_writer/microdump_writer.cc",
        "client/linux/log/log.cc",
        "client/linux/crash_generation/crash_generation_client.cc",
        "common/linux/elfutils.cc",
        "common/linux/file_id.cc",
        "common/linux/guid_creator.cc",
        "common/linux/linux_libc_support.cc",
        "common/linux/memory_mapped_file.cc",
        "common/linux/safe_readlink.cc",
        "common/linux/breakpad_getcontext.S",
    ],
}
BREAKPAD["android"] = BREAKPAD["linux"]
# An app on iOS has no second process that could take the reports.
BREAKPAD["ios"] = [
    name
    for name in BREAKPAD["macos"]
    if not name.endswith(("crash_generation_client.cc", "MachIPC.mm", "bootstrap_compat.cc"))
]
