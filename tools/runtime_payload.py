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
    if not parts:
        return False
    if parts[0] == 'symbols' and parts[-1].endswith(('.debug', '.exe')):
        return True
    if parts[0] == 'engine' and parts[-1].endswith(('.o', '.sha256', 'build_state.json')):
        return True
    if len(parts) == 1 and (parts[0] in {'studio.o', 'app-resource.o', 'build.log'}
                            or parts[0].endswith('.exe.debug')):
        return True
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


def redundant_files(names):
    """Return omitted paths only for the audited single-interpreter Windows layout."""
    paths = set(names)
    interpreters = {p.rsplit('/', 1)[-1] for p in paths if p.endswith('.dll')}
    site = 'chemistry_python/Lib/site-packages/'
    nmr = 'chemistry_runtime/nmr-ml-site/'
    omit = set()
    if ('chemistry_python/python310.dll' not in paths
            or any(dll.startswith('python3') and dll[6:-4].isdigit()
                   and dll not in ('python3.dll', 'python310.dll') for dll in interpreters)
            or nmr + 'csp5/api.py' not in paths):
        return omit

    # These extensions cannot be loaded by 3.10. Never infer ABI from directory names.
    obsolete = set()
    for module, marker, roots in (
        ('scipy', '_lib/_ccallback_c', ('scipy', 'scipy.libs', 'scipy-1.15.3.dist-info')),
        ('sklearn', '__check_build/_check_build', ('sklearn', 'scikit_learn-1.6.1.dist-info')),
        ('pyarrow', 'lib', ('pyarrow', 'pyarrow-19.0.1.dist-info')),
    ):
        stem = module + '/' + marker
        if nmr + stem + '.cp312-win_amd64.pyd' not in paths:
            continue
        if any(p.startswith(nmr + module + '/') and p.endswith('.pyd')
               and not p.endswith('.cp312-win_amd64.pyd') for p in paths):
            continue
        # PyArrow was only for CSP5's separate Parquet batch CLI. The editor uses predict_mols.
        if module != 'pyarrow' and site + stem + '.cp310-win_amd64.pyd' not in paths:
            continue
        obsolete.update(roots)

    # chemistry_open appends nmr-ml-site after the interpreter's own site-packages.
    for module in ('sympy', 'networkx', 'torchgen', 'functorch', 'fsspec', 'joblib',
                   'filelock', 'jinja2', 'packaging', 'tqdm', 'cloudpickle', 'markupsafe'):
        if site + module + '/__init__.py' in paths and nmr + module + '/__init__.py' in paths:
            obsolete.add(module)
    for path in paths:
        if path.startswith(nmr):
            rel = path[len(nmr):]
            folder = rel.split('/')[0]
            if folder in obsolete or (rel == 'threadpoolctl.py' and site + rel in paths):
                if not rel.split('/')[-1].lower().startswith(('license', 'copying', 'notice', 'copyright')):
                    omit.add(path)
        elif path.startswith(site) and path.endswith(('.dll.a', '.lib')) and '.cp310-win_amd64.' in path:
            omit.add(path)
    return omit
