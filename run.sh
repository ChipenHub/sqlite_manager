#!/usr/bin/env bash

make build/main
STUDENT_ADMIN_USER='admin' STUDENT_ADMIN_PASSWORD='111' exec ./build/main
