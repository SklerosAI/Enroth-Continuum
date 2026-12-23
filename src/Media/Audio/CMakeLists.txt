cmake_minimum_required(VERSION 3.27 FATAL_ERROR)

set(MEDIA_AUDIO_SOURCES
        AudioPlayer.cpp
        AudioSamplePool.cpp
        OpenALAudioDataSource.cpp
        OpenALSoundProvider.cpp
        OpenALTrack16.cpp
        OpenALSample16.cpp
        SoundList.cpp)

set(MEDIA_AUDIO_HEADERS
        AudioPlayer.h
        AudioSamplePool.h
        OpenALAudioDataSource.h
        OpenALSoundProvider.h
        OpenALTrack16.h
        OpenALSample16.h
        OpenALUpdateThread.h
        SoundInfo.h
        SoundList.h)

add_library(media_audio STATIC ${MEDIA_AUDIO_SOURCES} ${MEDIA_AUDIO_HEADERS})
add_library(media_audio_archive STATIC GameSoundArchive.cpp GameSoundArchive.h)
target_link_libraries(media_audio_archive PUBLIC engine_resource_archive library_snd utility)
target_check_style(media_audio_archive)
target_check_style(media_audio)
target_link_libraries(media_audio
        PUBLIC
        utility
        media_audio_archive
        library_snd
        library_filesystem_lowercase
        library_filesystem_native
        application
        # PRIVATE # TODO(captainurist): should be private
        OpenAL::OpenAL)

if(OE_BUILD_TESTS)
    add_library(test_media_audio_archive OBJECT Tests/GameResourceArchives_ut.cpp)
    target_link_libraries(test_media_audio_archive PUBLIC testing_unit media_audio_archive library_filesystem_memory
        library_filesystem_native library_filesystem_lowercase engine_events)
    target_check_style(test_media_audio_archive)
    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_media_audio_archive)
endif()
