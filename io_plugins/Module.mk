plugindlls            += \
    io_launchpad \
    io_dummy \
    io_hidbridge

srcpp_io_hidbridge      := \
    io_hidbridge.cc

ldflags_io_hidbridge    := \
    -lsetupapi -lhid

srcpp_io_dummy          := \
    io_dummy.cc

ldflags_io_launchpad    := \
    -lwinmm -lpsapi

srcpp_io_launchpad      := \
    io_launchpad.cc
