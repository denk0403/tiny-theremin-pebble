import json

top = '.'
out = 'build'


def options(ctx):
    ctx.load('pebble_sdk')


def configure(ctx):
    ctx.load('pebble_sdk')


def embed_tutorial(task):
    task.outputs[0].write(json.dumps(task.inputs[0].read(encoding='utf-8')))


def build(ctx):
    ctx.load('pebble_sdk')
    binaries = []
    bundle_env = ctx.env
    for platform in ctx.env.TARGET_PLATFORMS:
        ctx.env = ctx.all_envs[platform]
        ctx.set_group(ctx.env.PLATFORM_NAME)
        app_elf = '{}/pebble-app.elf'.format(ctx.env.BUILD_DIR)
        ctx.pbl_build(source=ctx.path.ant_glob('src/c/**/*.c'), target=app_elf, bin_type='app')
        binaries.append({'platform': platform, 'app_elf': app_elf})
    ctx.env = bundle_env
    ctx.set_group('bundle')
    # Pebble's JS bundler resolves modules from build/js.
    tutorial = ctx.path.find_or_declare('js/tutorial.json')
    ctx(rule=embed_tutorial, source='config.html', target=tutorial)
    ctx.pbl_bundle(binaries=binaries, js=ctx.path.ant_glob('src/pkjs/**/*.js') + [tutorial],
                   js_entry_file='src/pkjs/index.js')
