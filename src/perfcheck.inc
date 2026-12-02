/* Explicit diagnostic mode only; all measurements use the real worker and native UI. */
static unsigned long long performance_us(LARGE_INTEGER begin,LARGE_INTEGER end,LARGE_INTEGER frequency) {
    return (unsigned long long)((end.QuadPart-begin.QuadPart)*1000000/frequency.QuadPart);
}
static int performance_selftest(App *app) {
    LARGE_INTEGER frequency,begin,end;unsigned passed=0,failed=0,i;BOOL ok=TRUE;
    unsigned long long total=0,maximum=0,elapsed,search_mean=0,search_max=0,selection_mean=0,selection_max=0;DWORD handles_before=0,handles_after=0,gdi_before,gdi_after;
    WCHAR target[96];size_t count=app->rows.count;
    if(!QueryPerformanceFrequency(&frequency))return 2;
    cc_logf("PERF start rows=%llu dpi=%d synthetic=1",(unsigned long long)count,app->dpi);
    layout_expect(count>=10000,"performance fixture contains at least 10000 records",&passed,&failed);
    if(count<10000)return 1;
    cc_copy(target,CC_COUNT(target),app->rows.items[count-1].v[0]);
    /* Warm font, theme and native control caches before comparing resources. */
    for(i=0;i<10;i++){ListView_SetItemState(app->list,-1,0,LVIS_SELECTED);ListView_SetItemState(app->list,(int)i,LVIS_SELECTED,LVIS_SELECTED);detail_refresh(app);layout_wait(app);}
    /* Include query and both window sizes in warmup; native theme/accessibility allocates lazily. */
    for(i=0;i<8;i++){
        SetWindowTextW(app->search,i%2?L"":target);if(!layout_wait(app))ok=FALSE;
        SetWindowPos(app->window,NULL,0,0,px(app, i%2?1180:760),px(app, i%2?780:480),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
        if(!layout_wait(app))ok=FALSE;
    }
    GetProcessHandleCount(GetCurrentProcess(),&handles_before);gdi_before=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    for(i=0;i<40;i++){
        QueryPerformanceCounter(&begin);SetWindowTextW(app->search,i%2?L"":target);if(!layout_wait(app))ok=FALSE;QueryPerformanceCounter(&end);
        elapsed=performance_us(begin,end,frequency);total+=elapsed;if(elapsed>maximum)maximum=elapsed;
        if((i%2&&app->rows.count!=count)||(!(i%2)&&app->rows.count!=1))ok=FALSE;
    }
    search_mean=total/40;search_max=maximum;
    cc_logf("PERF search iterations=40 mean_us=%llu max_us=%llu debounce_ms=%u",total/40,maximum,(unsigned)CC_SEARCH_DEBOUNCE_MS);
    layout_expect(ok,"repeated end-record search and clear return correct results",&passed,&failed);
    total=0;maximum=0;
    for(i=0;i<100;i++){
        QueryPerformanceCounter(&begin);
        ListView_SetItemState(app->list,-1,0,LVIS_SELECTED);ListView_SetItemState(app->list,(int)(i*97%count),LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
        if(!layout_wait(app))ok=FALSE;
        QueryPerformanceCounter(&end);elapsed=performance_us(begin,end,frequency);total+=elapsed;if(elapsed>maximum)maximum=elapsed;
    }
    selection_mean=total/100;selection_max=maximum;
    cc_logf("PERF selection iterations=100 mean_us=%llu max_us=%llu",total/100,maximum);
    total=0;maximum=0;
    for(i=0;i<40;i++){
        QueryPerformanceCounter(&begin);SetWindowPos(app->window,NULL,0,0,px(app, i%2?1180:760),px(app, i%2?780:480),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
        if(!layout_wait(app))ok=FALSE;QueryPerformanceCounter(&end);elapsed=performance_us(begin,end,frequency);total+=elapsed;if(elapsed>maximum)maximum=elapsed;
    }
    cc_logf("PERF resize iterations=40 mean_us=%llu max_us=%llu",total/40,maximum);
    GetProcessHandleCount(GetCurrentProcess(),&handles_after);gdi_after=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    cc_logf("PERF resources handles_before=%lu handles_after=%lu gdi_before=%lu gdi_after=%lu",handles_before,handles_after,gdi_before,gdi_after);
    layout_expect(ok,"selection and resize operations finish without pending work",&passed,&failed);
    if(handles_after>handles_before+2||gdi_after>gdi_before+2){
        DWORD handles_settled=0,gdi_settled;BOOL repeated=TRUE;
        /* Repeat the same operation mix to distinguish a growing leak from initial system caches. */
        for(i=0;i<40;i++){
            SetWindowTextW(app->search,i%2?L"":target);if(!layout_wait(app))repeated=FALSE;
            ListView_SetItemState(app->list,-1,0,LVIS_SELECTED);
            ListView_SetItemState(app->list,0,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);if(!layout_wait(app))repeated=FALSE;
            SetWindowPos(app->window,NULL,0,0,px(app, i%2?1180:760),px(app, i%2?780:480),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);if(!layout_wait(app))repeated=FALSE;
        }
        GetProcessHandleCount(GetCurrentProcess(),&handles_settled);gdi_settled=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
        cc_logf("PERF resources.repeat operations=120 handles_before=%lu handles_after=%lu gdi_before=%lu gdi_after=%lu",handles_after,handles_settled,gdi_after,gdi_settled);
        layout_expect(repeated&&handles_settled<=handles_after+2&&gdi_settled<=gdi_after+2,"repeated identical workload does not continue growing handles or GDI",&passed,&failed);
    }else layout_expect(TRUE,"warmed search selection resize cycles retain stable handle and GDI counts",&passed,&failed);
    layout_responsive(app, &passed,&failed);
    cc_logf("PERF retained_metrics search_mean_us=%llu search_max_us=%llu selection_mean_us=%llu selection_max_us=%llu",search_mean,search_max,selection_mean,selection_max);
    cc_logf("PERF summary passed=%u failed=%u rows=%llu",passed,failed,(unsigned long long)count);
    return failed?1:0;
}
