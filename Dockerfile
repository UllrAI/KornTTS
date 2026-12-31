FROM python:3.13-alpine AS build
WORKDIR /src
COPY web/korntts.wasm build/korntts.wasm
COPY tools/site.py tools/
COPY web web
COPY wasm/korntts.mjs wasm/
COPY assets assets
COPY LICENSE MODEL-LICENSE NOTICE ./
COPY LICENSES LICENSES
RUN python3 tools/site.py

FROM nginx:stable-alpine
COPY web/nginx.conf /etc/nginx/conf.d/default.conf
COPY --from=build /src/build/site /srv/site
EXPOSE 8080
