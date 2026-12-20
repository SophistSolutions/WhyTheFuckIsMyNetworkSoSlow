export TOP_ROOT=$(abspath ../)/
StroikaSourceRoot=$(TOP_ROOT)ThirdPartyComponents/Stroika/StroikaRoot/

.DEFAULT_GOAL := help

VERSION=$(shell dos2unix < ../APP_VERSION | xargs echo -n)
VERSION_Final=$(shell $(StroikaSourceRoot)Build/Scripts/ExtractVersionInformation ../APP_VERSION FinalBuild)
DETECTED_HOST_OS=$(shell $(StroikaSourceRoot)Build/Scripts/DetectedHostOS)

# The tag of the Stroika build images WTF's are built on (each Dockerfile's BASE_IMAGE): the Stroika release WTF's
# submodule is (3.0d25), or for a development version the release before it (3.0d26x -> 3.0d25; by decrementing the
# number, so not across stages - 3.0a1x). A release's images stay put, while v3 moves with every rebuild of Stroika's.
# When the submodule needs newer images than that release's (an upgrade note says they changed), set this to v3 until
# that release ships.
# v3 until Stroika v3.0d26 ships: 3.0d26 builds its third-party components with Conan, which 3.0d25's images lack
STROIKA_BUILD_IMAGE_TAG?=v3
STROIKA_BUILD_IMAGE_TAG?=$(shell v=$$(tr -d '\r\n' < $(StroikaSourceRoot)STROIKA_VERSION); if [ "$${v%x}" != "$$v" ]; then v=$${v%x}; n=$${v##*[!0-9]}; v=$${v%$$n}$$((n-1)); fi; echo $$v)


help:
	@echo "make build-images to create the docker images on your computer"
	@echo "to run the image, use:"
	@echo "    docker run -it sophistsolutionsinc/whythefuckismynetworksoslow-ubuntu-2604   OR"
	@echo "n.b. use --security-opt seccomp=unconfined to run debugger (ptrace/address randomization disable)"
	@echo "and first thing when you run docker image, cat ReadMe.md"
	@echo "make run-test-container WTF_TREE=... CONFIGURATION=... to run a WTF build on the host network (Linux)"
	@echo "make test-deb-install DEB=... to install a built .deb in a clean ubuntu:26.04 container and run it"


DOCKER_BUILD_EXTRAS_?=\

DEFAULT_IMAGES_?=

## NOTE: Since these can be slow/big, the IMAGES arg can be given on the commandline to override this
ifeq (${DETECTED_HOST_OS},Linux)
DEFAULT_IMAGES_+= sophistsolutionsinc/whythefuckismynetworksoslow-ubuntu-2204
DEFAULT_IMAGES_+= sophistsolutionsinc/whythefuckismynetworksoslow-ubuntu-2404
DEFAULT_IMAGES_+= sophistsolutionsinc/whythefuckismynetworksoslow-ubuntu-2604
endif
ifneq ($(findstring $(DETECTED_HOST_OS),MSYS-Cygwin),)
DEFAULT_IMAGES_+= sophistsolutionsinc/whythefuckismynetworksoslow-windows-vs2k26
endif

IMAGES?=${DEFAULT_IMAGES_}

build-images:
	${MAKE} --no-print-directory ${IMAGES}


sophistsolutionsinc/whythefuckismynetworksoslow-windows-vs2k26:
	docker build -f Windows-VS2k26/Dockerfile --build-arg BASE_IMAGE=sophistsolutionsinc/stroika-buildvm-windows-msys-vs2k26:${STROIKA_BUILD_IMAGE_TAG} -t $@ -m 2G .

sophistsolutionsinc/whythefuckismynetworksoslow-ubuntu-2204:
	docker build -f Ubuntu-2204/Dockerfile --build-arg BASE_IMAGE=sophistsolutionsinc/stroika-buildvm-ubuntu2204-small:${STROIKA_BUILD_IMAGE_TAG} -t $@ ${DOCKER_BUILD_EXTRAS_} .

sophistsolutionsinc/whythefuckismynetworksoslow-ubuntu-2404:
	docker build -f Ubuntu-2404/Dockerfile --build-arg BASE_IMAGE=sophistsolutionsinc/stroika-buildvm-ubuntu2404-small:${STROIKA_BUILD_IMAGE_TAG} -t $@ ${DOCKER_BUILD_EXTRAS_} .

sophistsolutionsinc/whythefuckismynetworksoslow-ubuntu-2604:
	docker build -f Ubuntu-2604/Dockerfile --build-arg BASE_IMAGE=sophistsolutionsinc/stroika-buildvm-ubuntu2604-small:${STROIKA_BUILD_IMAGE_TAG} -t $@ ${DOCKER_BUILD_EXTRAS_} .


tag-images:
	for image in ${IMAGES}; do \
		docker tag $${image} $${image}:v1; \
	done
# ifeq ($(STROIKA_VERSION_Final),true)
# 	for image in ${IMAGES}; do  \
# 		docker tag $${image} $${image}:${STROIKA_VERSION}; \
# 	done
# endif


push-images:
	#if you get errors doing this (permission denied) make sure you ran docker login (as sophists - else no permission to push these)
	for image in ${IMAGES}; do \
		docker push $${image}:latest; \
		docker push $${image}:v1; \
	done
# ifeq ($(STROIKA_VERSION_Final),true)
# 	for image in ${IMAGES}; do  \
# 		docker push $${image}:${STROIKA_VERSION}; \
# 	done
# endif


# WTF-Dev-NNNN: long-lived containers to work and debug in (ssh, VS Code Remote-SSH), made as Stroika's
# stroika-dev-containers makes its Stroika-Dev-NNNN: each is WTF's build image NNNN plus Stroika's dev layer
# (Build/Docker/Stroika-Dev/Dockerfile - sshd, dev tools, and the entrypoint that starts sshd and keeps the container's
# host keys), and mounts the host's /Sandbox. make dev-containers makes all three, make dev-container-2604 one; to
# recreate one, docker rm -f it first. (Run by hand, without a terminal: TERM=xterm CMD2RUN=true STOP_AT_END=0 make ...)
WTF_DEV_PORT_2204=11223
WTF_DEV_PORT_2404=11224
WTF_DEV_PORT_2604=11225
# Their sshd host keys, kept on the host so a recreated container keeps them - not under /Sandbox, which every container
# mounts (as Stroika's STROIKA_DEV_HOST_KEYS_DIR)
WTF_DEV_HOST_KEYS_DIR?=${HOME}/.local/state/wtf-dev-containers

dev-containers:
ifeq (${DETECTED_HOST_OS},Linux)
	for v in 2204 2404 2604; do $(MAKE) --no-print-directory dev-container-$$v || exit $$?; done
endif

# --init: Docker's init as PID 1 reaps what is orphaned into it (the entrypoint ends exec'ing sshd -D), as in Stroika's
dev-container-%: sophistsolutionsinc/whythefuckismynetworksoslow-ubuntu-%
	cd ${StroikaSourceRoot}Build/Docker && docker build -f Stroika-Dev/Dockerfile --build-arg BASED_ON_IMAGE=sophistsolutionsinc/whythefuckismynetworksoslow-ubuntu-$* -t sophistsolutionsinc/whythefuckismynetworksoslow-dev-$* .
	mkdir -p ${WTF_DEV_HOST_KEYS_DIR}/WTF-Dev-$* && chmod 700 ${WTF_DEV_HOST_KEYS_DIR}/WTF-Dev-$*
	cd ${StroikaSourceRoot} && SANDBOX_FROM=/Sandbox CONTAINER_NAME=WTF-Dev-$* CONTAINER_IMAGE=sophistsolutionsinc/whythefuckismynetworksoslow-dev-$* INCLUDE_EXTRA_PERSONAL_MOUNT_FILES=1 EXTRA_DOCKER_ARGS="--init --publish ${WTF_DEV_PORT_$*}:22 --restart=unless-stopped -v ${WTF_DEV_HOST_KEYS_DIR}/WTF-Dev-$*:/etc/ssh/persistent-host-keys" ECHO_DOCKER_COMMANDS=1 ACTUAL_RUN_CMD="/usr/local/bin/stroika-dev-entrypoint.sh" Build/Scripts/RunInDockerEnvironment

start-dev-containers:
ifeq (${DETECTED_HOST_OS},Linux)
	for i in WTF-Dev-2204 WTF-Dev-2404 WTF-Dev-2604; do docker start $$i; done
endif


# Run a WTF build from a tree on this host, on the host network - so discovery sees the real LAN - side by side with an
# installed WTF service: its own data volume (AppSettings.json and the database), seeded with a WebServerPort other
# than the service's (80 by default; 8080 on medusa). Ctrl+C stops it. The tree is mounted at its own path, so its links
# still resolve. TEST_CONTAINER_DOCKER_ARGS replaces -it: e.g. "-d --cpus=2" runs it in the background, capped at 2 CPUs
# (docker stop wtf-test ends it). The container, named TEST_CONTAINER_NAME, is kept when it stops - so after a crash
# `docker logs wtf-test` has what it wrote, and `docker cp wtf-test:/tmp .` a Debug build's trace file - and the next run
# removes it.
# --run-as-service, as Installers/Docker/entrypoint.sh, for the same reason: until
# https://github.com/SophistSolutions/Stroika/issues/1273 is fixed (3.0d26), only it shuts down cleanly on SIGTERM - under
# --run-directly, PID 1 ignored docker stop's, and was killed when its timeout ran out.
#	make run-test-container WTF_TREE=/Sandbox/claude/WTF-protagoras-2604 CONFIGURATION=Debug
WTF_TREE?=$(abspath ..)
CONFIGURATION?=Debug
TEST_CONTAINER_IMAGE?=sophistsolutionsinc/whythefuckismynetworksoslow-ubuntu-2604
TEST_CONTAINER_NAME?=wtf-test
TEST_CONTAINER_DATA_VOLUME?=wtf-test-data
TEST_CONTAINER_PORT?=18080
TEST_CONTAINER_DOCKER_ARGS?=-it

run-test-container:
ifneq (${DETECTED_HOST_OS},Linux)
	$(error run-test-container needs a Linux host - docker's host network)
endif
	-docker rm ${TEST_CONTAINER_NAME} > /dev/null 2>&1
	docker run --name ${TEST_CONTAINER_NAME} ${TEST_CONTAINER_DOCKER_ARGS} --network host \
		-v ${WTF_TREE}:${WTF_TREE} \
		-v ${TEST_CONTAINER_DATA_VOLUME}:/var/opt/WhyTheFuckIsMyNetworkSoSlow \
		${TEST_CONTAINER_IMAGE} \
		bash -c 'test -f /var/opt/WhyTheFuckIsMyNetworkSoSlow/AppSettings.json || echo "{ \"WebServerPort\": ${TEST_CONTAINER_PORT} }" > /var/opt/WhyTheFuckIsMyNetworkSoSlow/AppSettings.json; rm -f /run/WhyTheFuckIsMyNetworkSoSlow-Service.pid; exec ${WTF_TREE}/Builds/${CONFIGURATION}/WhyTheFuckIsMyNetworkSoSlow/WhyTheFuckIsMyNetworkSoSlow-Backend --run-as-service'


# Install a built .deb in a clean Ubuntu container - it has no systemd, so the postinst skips systemctl - and run the
# installed program: catches a missing package dependency (the control file's Depends: is empty).
#	make test-deb-install DEB=/Sandbox/claude/WTF-protagoras-2604/Builds/Release/WhyTheFuckIsMyNetworkSoSlow/<the .deb>
TEST_DEB_IMAGE?=ubuntu:26.04

test-deb-install:
ifeq (${DEB},)
	$(error test-deb-install needs DEB=<path to a .deb>)
endif
	docker run --rm -v $(abspath $(dir ${DEB})):/debs:ro ${TEST_DEB_IMAGE} \
		bash -c 'apt-get -qq update > /dev/null && apt-get -qq install -y /debs/$(notdir ${DEB}) && /opt/WhyTheFuckIsMyNetworkSoSlow/WhyTheFuckIsMyNetworkSoSlow-Backend --version'
