"""Import the rendered music as compressed, streaming loops. BuildMusic.ps1 runs this in the editor."""
import os

import unreal as ue

FOLDER = "/Game/PaddleLeague/Music"
source = os.environ["PADDLE_MUSIC"]
assets = ue.get_editor_subsystem(ue.EditorAssetSubsystem)

for name in ("Menu", "LastMinute"):
    task = ue.AssetImportTask()
    task.set_editor_properties(dict(filename=os.path.join(source, f"{name}.wav"), destination_path=FOLDER, destination_name=name,
                                    replace_existing=True, automated=True, save=False))
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    wave = assets.load_asset(f"{FOLDER}/{name}")
    if not isinstance(wave, ue.SoundWave):
        raise RuntimeError(f"{name} did not import as a sound wave")
    wave.set_editor_properties(dict(
        looping=True,
        # Not Bink: it blends the silence after the end into the first samples of every repeat, which ticks when notes
        # ring across the seam. With RAD Audio the seam is no rougher than any other bar line. PaddleMusicTest measures it.
        sound_asset_compression_type=ue.SoundAssetCompressionType.RAD_AUDIO,
        # 20 to 80 all mean level 5 of 9. This is level 7.
        compression_quality=88,
        # Keep the first chunk in memory, so a piece starts without a disk read.
        loading_behavior=ue.SoundWaveLoadingBehavior.RETAIN_ON_LOAD,
        virtualization_mode=ue.VirtualizationMode.PLAY_WHEN_SILENT,
    ))
    if not assets.save_loaded_asset(wave, False):
        raise RuntimeError(f"Could not save {name}")
    ue.log(f"Music asset {name}: {wave.get_editor_property('duration'):.3f} s")
ue.log("Music import passed")
