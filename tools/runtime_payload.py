"""Files used for development and diagnostics rather than application runtime."""


# Runtime-only files that are safe to omit from the installed application.
# Scope these rules to known layouts; similarly named files elsewhere may be assets.
TORCH_ROOTS = (
    'chemistry_python/Lib/site-packages/torch/',
    'python/Lib/site-packages/torch/',
    'chemistry_runtime/nmr-ml-site/torch/',
    'ocsr_runtime/venv/Lib/site-packages/torch/',
)


OCSR_SITE = ('ocsr_runtime', 'venv', 'lib', 'site-packages')
OCSR_EXTRA_PACKAGES = {
    'flask', 'gensim', 'google_auth', 'google_auth_oauthlib', 'grpc', 'grpcio',
    'hf_xet', 'huggingface_hub', 'oauthlib', 'requests_oauthlib', 'tensorboard',
    'tensorboard_data_server', 'tensorboardx', 'waitress', 'watchfiles', 'werkzeug',
}
OCSR_TEST_PACKAGES = {
    'matplotlib', 'networkx', 'numpy', 'onmt', 'pandas', 'rdkit', 'scipy',
    'skimage', 'sklearn', 'sympy', 'torchvision',
}


def ocsr_optional_file(parts):
    """Match audited files in the bundled Windows OCSR runtime."""
    parts = tuple(part.lower() for part in parts)
    if parts[:2] == ('ocsr_runtime', 'python-support') and len(parts) > 3:
        return parts[2] == 'pip' or parts[2].startswith('pip-')
    if parts[:4] != OCSR_SITE or len(parts) < 6:
        return False
    package = parts[4].split('-', 1)[0].split('.', 1)[0]
    if package in OCSR_EXTRA_PACKAGES:
        return True
    if package in OCSR_TEST_PACKAGES and {'test', 'tests'}.intersection(parts[5:-1]):
        return True
    return (parts[4:6] in (('rdkit', 'contrib'), ('torch', 'bin'))
            or (parts[4:6] == ('cv2', 'data') and parts[-1].startswith('haarcascade_')))


def development_file(parts):
    if ocsr_optional_file(parts):
        return True
    path = '/'.join(parts).lower()
    for root in TORCH_ROOTS:
        if path.startswith(root.lower()):
            name = path[len(root):]
            # Import/static libraries, C++ headers and CMake files serve extension builds.
            return (name.startswith(('include/', 'share/cmake/'))
                    or (name.startswith('lib/') and name.endswith('.lib')))
    if path.startswith(('chemistry_python/lib/site-packages/gensim/test/',
                        'ocsr_runtime/venv/lib/site-packages/gensim/test/')):
        return True
    return path in {
        'nmr_hose.cjs',
        'ai_plugins/composition-results/drawing-tools-plan.xml',
        'ai_plugins/composition-results/report.json',
        'ai_plugins/fixtures/palytoxin.json',
        'ai_plugins/palytoxin-fast.cdxml',
        'ai_plugins/palytoxin-rdkit.cdxml',
        'issue2_fix.md',
        'ai_plugins/scheme-regression-actions.xml',
        'ai_plugins/scheme-regression-result.json',
        'ai_plugins/selftest-actions.xml',
        'ai_plugins/selftest.py',
        'ai_plugins/regression_biomolecules.py',
        'ai_plugins/regression_composition.py',
        'ai_plugins/regression_layout.py',
        'ai_plugins/regression_shapes.py',
    }
